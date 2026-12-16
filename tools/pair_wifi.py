"""Create matching private Wi-Fi demo headers for the phone and S3."""
from pathlib import Path
import argparse
import secrets

hardware = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--app", type=Path, default=hardware.parent / "yiban-stage2-hardware")
args = parser.parse_args()
paths = [hardware / "include/wifi_pair.h", args.app / "src/comm/wifi_pair.h"]
if not all(p.parent.is_dir() for p in paths):
    parser.error("Phone checkout missing. Specify --app PATH")
keys = {p.read_bytes() for p in paths if p.exists()}
if len(keys) > 1:
    parser.error("Existing pairing headers differ. No files changed.")
key = keys.pop() if keys else ('#pragma once\n#define BOARD_PAIR_KEY "' + secrets.token_hex(24) + '"\n').encode()
for p in paths:
    if not p.exists():
        with p.open("xb") as output:
            output.write(key)
print("Paired local headers ready. Rebuild both targets after changing the key.")
