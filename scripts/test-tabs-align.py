#!/data/data/com.termux/files/usr/bin/python3 -S
# test-tabs-align.py — check status-tabs-align places each window label in the
# right column. Attaches a pty client so a client width is available, then
# asks tmux to expand the window loop and checks the label positions.
import os, pty, sys, time, fcntl, termios, struct, subprocess

BIN = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "src", "tmux"))
SESSION = "_tabs_align_test"


def run(*a):
    subprocess.run([BIN, *a], check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)


def expand(client, align):
    run("set", "-g", "status-tabs-align", align)
    out = subprocess.run(
        [BIN, "display-message", "-p", "-c", client, "-t", SESSION,
         "#{W:[#{window_name}]}"],
        capture_output=True, text=True, check=True).stdout.rstrip("\n")
    return out


def main():
    subprocess.run([BIN, "kill-server"], stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    run("new-session", "-d", "-s", SESSION, "sleep", "30")
    for _ in range(2):
        run("new-window", "-t", SESSION)
    for i, name in enumerate(("1", "2", "3")):
        run("rename-window", "-t", f"{SESSION}:{i}", name)
    run("set", "-g", "status-tabs", "on")
    run("set", "-g", "status-tabs-height", "1")
    run("set", "-g", "window-status-format", "#{window_name}")
    run("set", "-g", "window-status-current-format", "#{window_name}")

    pid, fd = pty.fork()
    if pid == 0:
        os.execvpe(BIN, [BIN, "attach-session", "-t", SESSION],
                   dict(os.environ, TERM="xterm-256color"))
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 10, 40, 0, 0))
    time.sleep(0.6)
    client = subprocess.run([BIN, "list-clients", "-F", "#{client_name}"],
                            capture_output=True, text=True,
                            check=True).stdout.splitlines()[0]

    bad = 0
    for align in ("left", "centre", "right"):
        out = expand(client, align)
        n = 3
        base, rem = divmod(len(out), n)
        widths = [base + (1 if i >= n - rem else 0) for i in range(n)]
        start = 0
        for i, w in enumerate(widths):
            label = f"[{i + 1}]"
            want = start + {"left": 0, "centre": (w - len(label)) // 2,
                            "right": w - len(label)}[align]
            got = out.find(label)
            if got != want:
                print(f"FAIL {align}: tab {i + 1} label at {got}, want {want}")
                bad += 1
            start += w

    os.kill(pid, 9)
    os.waitpid(pid, 0)
    subprocess.run([BIN, "kill-server"], stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    print("ok" if bad == 0 else f"{bad} failure(s)")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
