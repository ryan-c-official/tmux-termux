/* $OpenBSD: alerts.c,v 1.35 2026/07/10 13:38:45 nicm Exp $ */

/*
 * Copyright (c) 2015 Nicholas Marriott <nicholas.marriott@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include <sys/types.h>

#include <stdlib.h>

#include "tmux.h"

static int	alerts_fired;

static void	alerts_timer(int, short, void *);
static int	alerts_enabled(struct window *, int);
static void	alerts_callback(int, short, void *);
static void	alerts_reset(struct window *);

static int	alerts_action_applies(struct winlink *, const char *);
static int	alerts_check_all(struct window *);
static int	alerts_check_bell(struct window *);
static int	alerts_check_activity(struct window *);
static int	alerts_check_silence(struct window *);
static void	alerts_set_message(struct winlink *, const char *,
		    const char *);
static void	alerts_termux_notify(struct window *, int);

static TAILQ_HEAD(, window) alerts_list = TAILQ_HEAD_INITIALIZER(alerts_list);

static void
alerts_timer(__unused int fd, __unused short events, void *arg)
{
	struct window	*w = arg;

	log_debug("@%u alerts timer expired", w->id);
	alerts_queue(w, WINDOW_SILENCE);
}

static void
alerts_callback(__unused int fd, __unused short events, __unused void *arg)
{
	struct window	*w, *w1;
	int		 alerts;

	TAILQ_FOREACH_SAFE(w, &alerts_list, alerts_entry, w1) {
		alerts = alerts_check_all(w);
		log_debug("@%u alerts check, alerts %#x", w->id, alerts);

		if (alerts != 0)
			alerts_termux_notify(w, alerts);

		w->alerts_queued = 0;
		TAILQ_REMOVE(&alerts_list, w, alerts_entry);

		w->flags &= ~WINDOW_ALERTFLAGS;
		window_remove_ref(w, __func__);
	}
	alerts_fired = 0;
}

/*
 * Quote a string for safe use as one word in a POSIX shell command line.
 * Single quotes make everything literal; the only character needing care is
 * the single quote itself, which is closed, escaped and reopened.
 */
static char *
alerts_sh_quote(const char *s)
{
	struct evbuffer	*buf;
	const char	*cp;
	char		*out;
	size_t		 len;

	buf = evbuffer_new();
	if (buf == NULL)
		fatalx("out of memory");
	evbuffer_add(buf, "'", 1);
	for (cp = s; *cp != '\0'; cp++) {
		if (*cp == '\'')
			evbuffer_add(buf, "'\\''", 4);
		else
			evbuffer_add(buf, cp, 1);
	}
	evbuffer_add(buf, "'", 1);

	/* evbuffer data is not NUL-terminated, so copy by length. */
	len = EVBUFFER_LENGTH(buf);
	out = xmalloc(len + 1);
	memcpy(out, EVBUFFER_DATA(buf), len);
	out[len] = '\0';
	evbuffer_free(buf);
	return (out);
}

/*
 * Escape a string for use inside a single-quoted shell word. Unlike
 * alerts_sh_quote() this adds no surrounding quotes, so it is for text that
 * is already wrapped, such as the whole --action string.
 */
static char *
alerts_escape_sq(const char *s)
{
	struct evbuffer	*buf;
	const char	*cp;
	char		*out;
	size_t		 len;

	buf = evbuffer_new();
	if (buf == NULL)
		fatalx("out of memory");
	for (cp = s; *cp != '\0'; cp++) {
		if (*cp == '\'')
			evbuffer_add(buf, "'\\''", 4);
		else
			evbuffer_add(buf, cp, 1);
	}
	len = EVBUFFER_LENGTH(buf);
	out = xmalloc(len + 1);
	memcpy(out, EVBUFFER_DATA(buf), len);
	out[len] = '\0';
	evbuffer_free(buf);
	return (out);
}

/*
 * Raise an Android notification for a window that just alerted.
 *
 * Runs termux-notification through the job system with JOB_NOWAIT so the
 * server is never blocked. Skipped entirely when the option is off, when no
 * client is attached, or when a client is already looking at this window
 * (the user can see the alert already).
 *
 * Window and session names are untrusted, so they go through alerts_sh_quote()
 * before being pasted into the shell command line.
 */
static void
alerts_termux_notify(struct window *w, int alerts)
{
	struct winlink	*wl, *wl1;
	struct session	*s = NULL;
	struct client	*c;
	char		*qsess, *qwin, *cmd, *action, *xsocket, *qsess2, *escaped;
	const char	*why;
	int		 attached = 0;

	if (!options_get_number(global_options, "termux-notifications"))
		return;

	/* Pick a session for this window, preferring one with a client. */
	TAILQ_FOREACH(wl, &w->winlinks, wentry) {
		if (wl->session->attached != 0) {
			s = wl->session;
			break;
		}
		if (s == NULL)
			s = wl->session;
	}
	if (s == NULL)
		return;

	/* Mapped already? Then the alert is visible and needs no notification. */
	TAILQ_FOREACH(c, &clients, entry) {
		if (c->session != s)
			continue;
		attached = 1;
		if (s->curw != NULL && s->curw->window == w)
			return;
	}
	if (!attached)
		return;

	wl1 = winlink_find_by_window(&s->windows, w);
	if (wl1 == NULL)
		return;

	if (alerts & WINDOW_BELL)
		why = "Bell";
	else if (alerts & WINDOW_SILENCE)
		why = "No output";
	else
		why = "Activity";

	qsess = alerts_sh_quote(s->name);
	qwin = alerts_sh_quote(w->name);
	/*
	 * Build the action as plain shell text with each variable part quoted,
	 * then escape the whole thing once so it survives as a single word in
	 * the command line we hand to the shell. Actions are run by Termux:API
	 * under `dash -c` with no $PATH and no $TMUX, so the socket is named
	 * outright and /proc/self/exe stands in for the binary.
	 */
	xsocket = alerts_escape_sq(socket_path);
	qsess2 = alerts_escape_sq(s->name);
	/*
	 * socket_path is the full path, so it has to go to -S: -L takes a name
	 * and appends it to the socket directory, which doubles the path.
	 */
	xasprintf(&action, "/proc/%ld/exe -S '%s' select-window -t '%s':%u; "
	    "/proc/%ld/exe -S '%s' attach -t '%s'",
	    (long)getpid(), xsocket, qsess2, wl1->idx,
	    (long)getpid(), xsocket, qsess2);
	free(qsess2);
	free(xsocket);

	escaped = alerts_escape_sq(action);
	xasprintf(&cmd,
	    "termux-notification --id \"tmux-%s-%u\" --title %s "
	    "--content '%s' --priority high --action '%s' >/dev/null 2>&1",
	    s->name, wl1->idx, qwin, why, escaped);
	free(escaped);
	free(action);
	free(qsess);
	free(qwin);

	log_debug("@%u termux notification: %s", w->id, cmd);
	if (job_run(cmd, JOB_NOWAIT, NULL, NULL, s, "/", NULL, NULL, NULL,
	    NULL, -1, -1, -1) == NULL)
		log_debug("@%u termux notification failed to start", w->id);
	free(cmd);
}

static int
alerts_action_applies(struct winlink *wl, const char *name)
{
	int	action;

	/*
	 * {bell,activity,silence}-action determines when to alert: none means
	 * nothing happens, current means only do something for the current
	 * window and other means only for windows other than the current.
	 */

	action = options_get_number(wl->session->options, name);
	if (action == ALERT_ANY)
		return (1);
	if (action == ALERT_CURRENT)
		return (wl == wl->session->curw);
	if (action == ALERT_OTHER)
		return (wl != wl->session->curw);
	return (0);
}

static int
alerts_check_all(struct window *w)
{
	int	alerts;

	alerts	= alerts_check_bell(w);
	alerts |= alerts_check_activity(w);
	alerts |= alerts_check_silence(w);
	return (alerts);
}

void
alerts_check_session(struct session *s)
{
	struct winlink	*wl;

	RB_FOREACH(wl, winlinks, &s->windows)
		alerts_check_all(wl->window);
}

static int
alerts_enabled(struct window *w, int flags)
{
	if (flags & WINDOW_BELL) {
		if (options_get_number(w->options, "monitor-bell"))
			return (1);
	}
	if (flags & WINDOW_ACTIVITY) {
		if (options_get_number(w->options, "monitor-activity"))
			return (1);
	}
	if (flags & WINDOW_SILENCE) {
		if (options_get_number(w->options, "monitor-silence") != 0)
			return (1);
	}
	return (0);
}

void
alerts_reset_all(void)
{
	struct window	*w;

	RB_FOREACH(w, windows, &windows)
		alerts_reset(w);
}

static void
alerts_reset(struct window *w)
{
	struct timeval	tv;

	if (!event_initialized(&w->alerts_timer))
		evtimer_set(&w->alerts_timer, alerts_timer, w);

	w->flags &= ~WINDOW_SILENCE;
	event_del(&w->alerts_timer);

	timerclear(&tv);
	tv.tv_sec = options_get_number(w->options, "monitor-silence");

	log_debug("@%u alerts timer reset %u", w->id, (u_int)tv.tv_sec);
	if (tv.tv_sec != 0)
		event_add(&w->alerts_timer, &tv);
}

void
alerts_queue(struct window *w, int flags)
{
	alerts_reset(w);

	if ((w->flags & flags) != flags) {
		w->flags |= flags;
		log_debug("@%u alerts flags added %#x", w->id, flags);
	}

	if (alerts_enabled(w, flags)) {
		if (!w->alerts_queued) {
			w->alerts_queued = 1;
			TAILQ_INSERT_TAIL(&alerts_list, w, alerts_entry);
			window_add_ref(w, __func__);
		}

		if (!alerts_fired) {
			log_debug("alerts check queued (by @%u)", w->id);
			event_once(-1, EV_TIMEOUT, alerts_callback, NULL, NULL);
			alerts_fired = 1;
		}
	}
}

static int
alerts_check_bell(struct window *w)
{
	struct winlink	*wl;
	struct session	*s;

	if (~w->flags & WINDOW_BELL)
		return (0);
	if (!options_get_number(w->options, "monitor-bell"))
		return (0);

	TAILQ_FOREACH(wl, &w->winlinks, wentry)
		wl->session->flags &= ~SESSION_ALERTED;

	TAILQ_FOREACH(wl, &w->winlinks, wentry) {
		/*
		 * Bells are allowed even if there is an existing bell (so do
		 * not check WINLINK_BELL).
		 */
		s = wl->session;
		if (s->curw != wl || s->attached == 0) {
			wl->flags |= WINLINK_BELL;
			server_status_session(s);
		}
		if (!alerts_action_applies(wl, "bell-action"))
			continue;
		events_fire_winlink("alert-bell", wl);

		if (s->flags & SESSION_ALERTED)
			continue;
		s->flags |= SESSION_ALERTED;

		alerts_set_message(wl, "Bell", "visual-bell");
	}

	return (WINDOW_BELL);
}

static int
alerts_check_activity(struct window *w)
{
	struct winlink	*wl;
	struct session	*s;

	if (~w->flags & WINDOW_ACTIVITY)
		return (0);
	if (!options_get_number(w->options, "monitor-activity"))
		return (0);

	TAILQ_FOREACH(wl, &w->winlinks, wentry)
		wl->session->flags &= ~SESSION_ALERTED;

	TAILQ_FOREACH(wl, &w->winlinks, wentry) {
		if (wl->flags & WINLINK_ACTIVITY)
			continue;
		s = wl->session;
		if (s->curw != wl || s->attached == 0) {
			wl->flags |= WINLINK_ACTIVITY;
			server_status_session(s);
		}
		if (!alerts_action_applies(wl, "activity-action"))
			continue;
		events_fire_winlink("alert-activity", wl);

		if (s->flags & SESSION_ALERTED)
			continue;
		s->flags |= SESSION_ALERTED;

		alerts_set_message(wl, "Activity", "visual-activity");
	}

	return (WINDOW_ACTIVITY);
}

static int
alerts_check_silence(struct window *w)
{
	struct winlink	*wl;
	struct session	*s;

	if (~w->flags & WINDOW_SILENCE)
		return (0);
	if (options_get_number(w->options, "monitor-silence") == 0)
		return (0);

	TAILQ_FOREACH(wl, &w->winlinks, wentry)
		wl->session->flags &= ~SESSION_ALERTED;

	TAILQ_FOREACH(wl, &w->winlinks, wentry) {
		if (wl->flags & WINLINK_SILENCE)
			continue;
		s = wl->session;
		if (s->curw != wl || s->attached == 0) {
			wl->flags |= WINLINK_SILENCE;
			server_status_session(s);
		}
		if (!alerts_action_applies(wl, "silence-action"))
			continue;
		events_fire_winlink("alert-silence", wl);

		if (s->flags & SESSION_ALERTED)
			continue;
		s->flags |= SESSION_ALERTED;

		alerts_set_message(wl, "Silence", "visual-silence");
	}

	return (WINDOW_SILENCE);
}

static void
alerts_set_message(struct winlink *wl, const char *type, const char *option)
{
	struct client	*c;
	int		 visual;

	/*
	 * We have found an alert (bell, activity or silence), so we need to
	 * pass it on to the user. For each client attached to this session,
	 * decide whether a bell, message or both is needed.
	 *
	 * If visual-{bell,activity,silence} is on, then a message is
	 * substituted for a bell; if it is off, a bell is sent as normal; both
	 * mean both a bell and message is sent.
	 */

	visual = options_get_number(wl->session->options, option);
	TAILQ_FOREACH(c, &clients, entry) {
		if (c->session != wl->session || c->flags & CLIENT_CONTROL)
			continue;

		if (visual == VISUAL_OFF || visual == VISUAL_BOTH)
			tty_putcode(&c->tty, TTYC_BEL);
		if (visual == VISUAL_OFF)
			continue;
		if (c->session->curw == wl) {
			status_message_set(c, -1, 1, 0, 0,
			    "%s in current window", type);
		} else {
			status_message_set(c, -1, 1, 0, 0,
			    "%s in window %d", type, wl->idx);
		}
	}
}
