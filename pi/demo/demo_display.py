"""Pin cockpit status above scrolling log lines. Run as the final pipeline stage."""
import os
import shutil
import sys
import textwrap


def display(lines, out):
    if not out.isatty() or os.environ.get("TERM") == "dumb":
        for line in lines:
            out.write(line)
        return

    layout = None
    status = "Waiting for cockpit telemetry..."
    try:
        for line in lines:
            is_status = line.startswith("status: ")
            if is_status:
                status = line[len("status: "):].strip()
            width, height = shutil.get_terminal_size()
            rows = textwrap.wrap(status, width=max(1, width - 1))
            count = min(len(rows), max(0, height - 2))
            geometry = (width, height, count)
            if geometry != layout:
                # Change the scroll region and put log output at its lower edge.
                out.write(f"\033[r\033[{count + 1};{height}r\033[{height};1H")
            if geometry != layout or is_status:
                out.write("\0337")
                for idx, row in enumerate(rows[:count], 1):
                    out.write(f"\033[{idx};1H\033[2K{row}")
                out.write("\0338")
            if not is_status or count == 0:
                out.write(line)
            out.flush()
            layout = geometry
    except KeyboardInterrupt:
        pass
    finally:
        out.write("\033[r\033[999;1H\n")
        out.flush()


if __name__ == "__main__":
    display(sys.stdin, sys.stdout)
