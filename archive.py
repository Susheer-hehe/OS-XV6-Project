"""Run QEMU and append flushed guest events to a host-side JSON Lines file."""
import json
import struct
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

EVENT = struct.Struct("<QQQQiiii16s")
KINDS = ("boot", "fork", "exec", "exit")
COUNT = 4096
IMAGE = Path("fs.img")
ARCHIVE = Path("process-history.jsonl")


def snapshot():
    with IMAGE.open("rb") as image:
        image.seek(-COUNT * EVENT.size, 2)
        data = image.read()
    records = {}
    for slot, fields in enumerate(EVENT.iter_unpack(data)):
        seq, tick, cpu, size, pid, parent, status, kind, name = fields
        if seq and (seq - 1) % COUNT == slot and 0 <= kind < len(KINDS):
            records[seq] = dict(seq=seq, tick=tick, event=KINDS[kind], pid=pid,
                                parent=parent or None, cpu_ticks=cpu, vbytes=size,
                                status=status if kind == 3 else None,
                                name=name.split(b"\0")[0].decode(errors="replace"))
    return records


def collect(out, session, last, final=False):
    rows = snapshot()
    if not rows:
        return last
    latest = max(rows)
    first = max(last + 1, latest - COUNT + 1)
    if first > last + 1:
        out.write(json.dumps(dict(session=session, missing=[last + 1, first - 1])) + "\n")
        last = first - 1
    for seq in range(first, latest + 1):
        if seq not in rows and not final:
            break  # Guest may still be flushing a batch across the ring boundary.
        row = rows.get(seq, dict(seq=seq, event="unavailable"))
        out.write(json.dumps(dict(session=session, **row)) + "\n")
        last = seq
    out.flush()
    return last


def main():
    session = datetime.now(timezone.utc).isoformat()
    last = max(snapshot(), default=0)
    with ARCHIVE.open("a", encoding="utf-8") as out:
        with subprocess.Popen(sys.argv[1:]) as guest:
            try:
                while guest.poll() is None:
                    time.sleep(1)
                    last = collect(out, session, last)
            except KeyboardInterrupt:
                guest.terminate()
            except Exception:
                guest.terminate()
                raise
            finally:
                guest.wait()
                collect(out, session, last, final=True)
            return guest.returncode


if __name__ == "__main__":
    sys.exit(main())
