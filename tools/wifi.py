"""Give the board your Wi-Fi, once. It needs it only to get the time for the clock mode.

  launchctl remove onbit     # the port can have only one user
  uv run --with pyserial --no-project python tools/wifi.py
  mac/start.sh

The board has 2.4 GHz Wi-Fi only. The password goes over USB and stays in the flash of the board, not encrypted:
someone who has the board can read it. A guest network is a good choice. Run it again to change the network."""
import getpass, pathlib, sys, time
sys.path.insert(0, str(pathlib.Path(__file__).parents[1] / "mac"))
import status

name = input("Wi-Fi name (2.4 GHz), or nothing to make the board forget it: ")
password = getpass.getpass("Password: ") if name else ""
if "\t" in name:
    sys.exit("A tab in the name does not work")
port = status.connect()
print(status.say(port, f"WIFI {name}\t{password}\n".encode()))
if name:  # start the board again, so it tries at once
    port.rts = True; time.sleep(.2); port.rts = False
    end, line = time.time() + 45, ""
    while time.time() < end and not line.startswith("WIFI"):
        line = port.readline().decode("ascii", "replace").strip()
    print(line if line.startswith("WIFI") else "No answer from the board")
