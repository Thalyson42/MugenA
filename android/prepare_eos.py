"""Stage the private Android SDK and public game client configuration locally."""
import os
import re
import sys
from pathlib import Path
from zipfile import ZipFile

dest = Path(__file__).resolve().parent / "eos"
dest.mkdir(exist_ok=True)
fields = ["PRODUCT_ID", "SANDBOX_ID", "DEPLOYMENT_ID", "CLIENT_ID", "CLIENT_SECRET"]
config = {}
for field in fields:
    key = "EOS_" + field
    value = os.environ.get(key, "")
    if not re.fullmatch(r"[A-Za-z0-9_.+/=-]{1,256}", value):
        sys.exit(f"Missing or invalid {key}")
    config[key] = value

with ZipFile(sys.argv[1]) as sdk:
    headers = [n for n in sdk.namelist() if n.endswith("Include/eos_sdk.h")]
    aars = [n for n in sdk.namelist() if n.endswith("static-stdc++/aar/eossdk-StaticSTDC-release.aar")]
    if len(headers) != 1 or len(aars) != 1:
        sys.exit("Expected Android SDK with Include and static-stdc++ release AAR")
    prefix = headers[0][:-len("eos_sdk.h")]
    for name in sdk.namelist():
        if name.startswith(prefix) and name.endswith((".h", ".inl")):
            rel = name[len(prefix):]
            if not re.fullmatch(r"[a-zA-Z0-9_/-]+\.(h|inl)", rel) or rel.startswith("/"):
                sys.exit("Unexpected header path")
            path = dest / "include" / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(sdk.read(name))
    (dest / "eos.aar").write_bytes(sdk.read(aars[0]))
with ZipFile(dest / "eos.aar") as aar:
    (dest / "libEOSSDK.so").write_bytes(aar.read("jni/arm64-v8a/libEOSSDK.so"))
(dest / "client.h").write_text("".join(f'#define MUGEN_{k} "{v}"\n' for k, v in config.items()))
(dest / "scheme").write_text("eos." + config["EOS_CLIENT_ID"].lower())
