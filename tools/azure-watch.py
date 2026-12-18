"""Watch the board's Azure IoT Hub, or send it a message. Needs the Azure CLI signed in
(az login) and the azure-iot extension (az extension add --name azure-iot).

    python tools/azure-watch.py              show the device state and messages per minute
    python tools/azure-watch.py send "text"  send a message that appears in the Azure Pod

The hub has shared-key sign-in switched off by the subscription's policy, so the readings
cannot be streamed with "az iot hub monitor-events"; the hub's own message counter is used.
"""
import datetime
import json
import os
import subprocess
import sys

HUB = "embrinos-iot-hub"
DEVICE = "stm32h747-disco"
AZ = "az.cmd" if os.name == "nt" else "az"


def az(*args):
    env = dict(os.environ, MSYS_NO_PATHCONV="1")
    out = subprocess.run([AZ, *args], capture_output=True, text=True, env=env)
    if out.returncode != 0:
        sys.exit(out.stderr.strip() or "az failed")
    return out.stdout


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "send":
        az("iot", "device", "c2d-message", "send", "--auth-type", "login", "-n", HUB, "-d", DEVICE,
           "--data", sys.argv[2])
        print("sent")
        return
    state = json.loads(az("iot", "hub", "device-identity", "show", "--auth-type", "login", "-n", HUB,
                          "-d", DEVICE, "-o", "json"))
    print(f"{DEVICE}: {state['connectionState']}")
    hub_id = az("iot", "hub", "show", "-n", HUB, "--query", "id", "-o", "tsv").strip()
    start = (datetime.datetime.now(datetime.timezone.utc) - datetime.timedelta(minutes=30))
    data = json.loads(az("monitor", "metrics", "list", "--resource", hub_id, "--metric",
                         "d2c.telemetry.ingress.success", "--interval", "PT1M", "--aggregation", "Total",
                         "--start-time", start.strftime("%Y-%m-%dT%H:%MZ"), "-o", "json"))
    points = [(p["timeStamp"][11:16], int(p["total"])) for p in data["value"][0]["timeseries"][0]["data"]
              if p.get("total")]
    print("messages received per minute (UTC), last 30 minutes:")
    for when, count in points[-15:]:
        print(f"  {when}  {count}")
    print(f"total: {sum(c for _, c in points)}")


main()
