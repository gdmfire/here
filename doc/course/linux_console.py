#!/usr/bin/env python3
"""Run a command in the course BusyBox console and check its exit status."""

import argparse
import errno
import os
import pty
import re
import select
import subprocess
import sys
import time


def run(args):
    master, slave = pty.openpty()
    try:
        guest = subprocess.Popen(args.emulator, stdin=slave, stdout=slave, stderr=slave)
    finally:
        os.close(slave)

    deadline = time.monotonic() + args.timeout
    output = b""
    entered = False
    sent = False
    result = None
    try:
        while time.monotonic() < deadline:
            if not select.select([master], [], [], 0.5)[0]:
                continue
            try:
                chunk = os.read(master, 65536)
            except OSError as error:
                if error.errno != errno.EIO:
                    raise
                break
            if not chunk:
                break
            sys.stdout.buffer.write(chunk)
            sys.stdout.buffer.flush()
            output = (output + chunk)[-65536:]
            if not entered and b"Please press Enter to activate this console" in output:
                os.write(master, b"\r")
                entered = True
            if not sent and re.search(rb"(?:^|\n)[^\r\n]{0,96}[#$] $", output):
                command = "{\n" + args.guest_command + "\n}; rc=$?; " \
                    "printf '\\nCOURSE_GUEST_%s=%s\\n' EXIT \"$rc\""
                os.write(master, command.encode() + b"\r")
                sent = True
            exit_status = re.search(rb"(?:^|\n)COURSE_GUEST_EXIT=(\d+)\r*\n", output)
            if result is None and exit_status:
                result = int(exit_status[1])
                os.write(master, b"poweroff -f\r")
        if result is None:
            print("Guest command did not report its exit status", file=sys.stderr)
            return 1
        if guest.poll() is None:
            guest.wait(timeout=3)
        return result or guest.returncode
    except subprocess.TimeoutExpired:
        print("Guest did not power off", file=sys.stderr)
        return 1
    finally:
        if guest.poll() is None:
            guest.kill()
            guest.wait()
        os.close(master)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--timeout", type=int, default=180)
    parser.add_argument("--guest-command", required=True)
    parser.add_argument("emulator", nargs=argparse.REMAINDER)
    arguments = parser.parse_args()
    if arguments.emulator[:1] == ["--"]:
        arguments.emulator.pop(0)
    if not arguments.emulator:
        parser.error("missing emulator command after --")
    sys.exit(run(arguments))
