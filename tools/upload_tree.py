#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Copies a folder with its subfolders to the badge, over one badgelink
# connection. Files that are there with the same size are skipped: run it
# again after a break, and it goes on.
#   badgelink/tools/.venv/bin/python tools/upload_tree.py <folder> <folder on the badge>

import os
import sys
import time

tools = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../badgelink/tools")
sys.path.insert(0, tools)
from badgelink import Badgelink, BadgelinkConnection, BadgeUSB  # noqa: E402

src, dst = sys.argv[1], sys.argv[2].rstrip("/")
link = Badgelink(BadgelinkConnection(BadgeUSB()))
start, sent, bad, done = time.time(), 0, 0, 0
out = sys.stdout


def size_there(path):
    # An answer can get lost: ask again before it counts as a failure.
    for _ in range(4):
        try:
            return link.fs_stat(path).size
        except TimeoutError:
            time.sleep(1)
        except Exception:
            return -1
    return -1


def names_in(folder):
    try:
        return {e.name.upper() for e in link.fs_list(folder)}
    except Exception:
        link.fs_mkdir(folder)
        return set()


for path, folders, files in os.walk(src, followlinks=True):
    folders.sort()
    part = os.path.relpath(path, src)
    target = dst if part == "." else f"{dst}/{part}"
    have = names_in(target)
    for name in sorted(files):
        source, there = os.path.join(path, name), f"{target}/{name}"
        size = os.path.getsize(source)
        done += 1
        if name.upper() in have and size_there(there) == size:
            continue
        for attempt in range(3):
            sys.stdout = open(os.devnull, "w")
            try:
                link.fs_upload(there, source)
            except Exception as e:
                sys.stdout = out
                print(f"{there}: {e!r}, attempt {attempt + 1}", flush=True)
                time.sleep(1)
                continue
            finally:
                sys.stdout = out
            if size_there(there) == size:
                sent += size
                break
            print(f"{there}: wrong size on the badge", flush=True)
        else:
            bad += 1
        if done % 40 == 0:
            print(f"{done} files, {sent / 1024 / (time.time() - start):.0f} KB/s", flush=True)
print(f"done: {done} files, {sent} bytes sent in {time.time() - start:.0f} s, {bad} failed")
sys.exit(bad != 0)
