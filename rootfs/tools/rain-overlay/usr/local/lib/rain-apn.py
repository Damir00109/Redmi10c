#!/usr/bin/python3
# rain-apn.py — MCC/MNC -> APN from mobile-broadband-provider-info.
#
# Usage: rain-apn.py <mccmnc>   (e.g. 25020 for Tele2 RU)
# Prints the first APN value and exits 0; exits 1 if not found.
import sys
import xml.etree.ElementTree as ET

XML = "/usr/share/mobile-broadband-provider-info/serviceproviders.xml"

if len(sys.argv) < 2:
    sys.exit(2)
op = sys.argv[1].strip()
if len(op) < 5:
    sys.exit(1)
mcc = op[:3]
mnc = (op[3:].lstrip("0") or "0")

try:
    root = ET.parse(XML).getroot()
except Exception:
    sys.exit(1)

for prov in root.iter("provider"):
    for gsm in prov.findall("gsm"):
        for nid in gsm.findall("network-id"):
            if nid.get("mcc") != mcc:
                continue
            if (nid.get("mnc") or "").lstrip("0") != mnc:
                continue
            for apn in gsm.findall("apn"):
                value = apn.get("value")
                if value:
                    print(value)
                    sys.exit(0)
sys.exit(1)
