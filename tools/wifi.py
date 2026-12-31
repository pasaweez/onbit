"""Give the board your Wi-Fi, once. It needs it only to get the time for the clock mode.

  launchctl remove onbit     # the port can have only one user
  uv run --with pyserial --no-project python tools/wifi.py
  mac/start.sh

The board has 2.4 GHz Wi-Fi only. The password goes over USB and stays in the flash of the board, not encrypted:
someone who has the board can read it. A guest network is a good choice. Run it again to change the network."""
import getpass, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).parents[1] / "mac"))
import status

name = input("Wi-Fi name (2.4 GHz), or nothing to make the board forget it: ")
password = getpass.getpass("Password: ") if name else ""
if "\t" in name:
    sys.exit("A tab in the name does not work")
port = status.connect()
print(status.say(port, f"WIFI {name}\t{password}\n".encode()), "- take the power off and on, and the clock gets the time in a few seconds")
