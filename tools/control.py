#!/usr/bin/env python3
"""Sends steps to a running game's CIV3R_CONTROL socket and prints the answers.

    tools/control.py [-s SOCKET] [-t SECONDS] 'click 287 425' 'wait idle' 'shot /tmp/a.png'
    echo 'state' | tools/control.py -s SOCKET

The socket defaults to $CIV3R_CONTROL. Each step's answer is printed as it
arrives ("ok [result]" or "error: <message>"). A step that takes longer than
the timeout (wall-clock seconds) is cancelled: a wait then fails with the
game's state. After a failed or cancelled step the remaining ones are not
sent. If the game does not answer at all (it hangs without pumping
messages), this gives up.

Exit code: 0 if every step succeeded, 1 if one failed or was cancelled, 2 if
the game did not answer or went away. It waits for the socket to appear, so
it can be started right after the game.
"""

import argparse
import os
import socket
import sys
import time

# How long the game gets to answer a cancel before it counts as hung.
CANCEL_GRACE = 30


def connect(path, timeout):
    deadline = time.monotonic() + timeout
    while True:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            s.connect(path)
            return s
        except (FileNotFoundError, ConnectionRefusedError):
            s.close()
            if time.monotonic() > deadline:
                raise
            time.sleep(0.1)


class Lines:
    def __init__(self, sock):
        self.sock = sock
        self.buf = b""

    def read(self, timeout):
        """The next line, None on timeout, "" if the game closed the connection."""
        deadline = time.monotonic() + timeout
        while b"\n" not in self.buf:
            left = deadline - time.monotonic()
            if left <= 0:
                return None
            self.sock.settimeout(left)
            try:
                data = self.sock.recv(4096)
            except socket.timeout:
                return None
            if not data:
                return ""
            self.buf += data
        line, self.buf = self.buf.split(b"\n", 1)
        return line.decode("utf-8", "replace")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-s", "--socket", default=os.environ.get("CIV3R_CONTROL"), help="the game's CIV3R_CONTROL path")
    ap.add_argument("-t", "--timeout", type=float, default=300, help="seconds a step may take (300)")
    ap.add_argument("--connect-timeout", type=float, default=30, help="seconds to wait for the socket (30)")
    ap.add_argument("steps", nargs="*", help="steps to send; read from stdin, one per line, if none")
    args = ap.parse_args()
    if not args.socket:
        ap.error("no socket: pass -s or set CIV3R_CONTROL")
    steps = args.steps or sys.stdin.read().splitlines()
    steps = [s.strip() for s in steps if s.strip() and not s.strip().startswith("#")]

    with connect(args.socket, args.connect_timeout) as s:
        lines = Lines(s)
        for step in steps:
            s.sendall((step + "\n").encode())
            answer = lines.read(args.timeout)
            if answer is None:
                print(f"{step}: no answer after {args.timeout:g} s, cancelling", file=sys.stderr, flush=True)
                s.sendall(b"cancel\n")
                # Two answers: the cancel's and the step's, in either order.
                for _ in range(2):
                    answer = lines.read(CANCEL_GRACE)
                    if not answer:
                        print(f"{step}: the game does not answer; it hangs", file=sys.stderr)
                        return 2
                    print(answer, flush=True)
                return 1
            if answer == "":
                if step == "quit":
                    return 0
                print(f"{step}: the game closed the connection", file=sys.stderr)
                return 2
            print(answer, flush=True)
            if answer.startswith("error"):
                return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
