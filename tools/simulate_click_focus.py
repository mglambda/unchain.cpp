#!/usr/bin/env python3
import urllib.request
import json
import sys

# Wow, localhost. Very distributed. Much cloud.
url = "http://127.0.0.1:8123/v1/simulate_click_focus"

# The most basic-bitch payload imaginable
payload = {
    "button": "Left",
    # added for gnome because panel bar is 32 pixels high
    # TODO: remove this
    "y_offset": 32
}

# Encoding it because Python 3 still acts like bytes and strings are mortal enemies
data = json.dumps(payload).encode("utf-8")

# Constructing the request like it's 2012
req = urllib.request.Request(
    url, 
    data=data, 
    headers={"Content-Type": "application/json"}, 
    method="POST"
)

print(f"Shooting a POST request to {url}...")
print(f"Payload: {payload}")
print("If your C++ server is still breathing, it should log this. But let's be real, it's probably gonna crash.")
print("-" * 50)

try:
    with urllib.request.urlopen(req, timeout=3) as response:
        print(f"Status Code: {response.status}")
        print(f"Response Body: {response.read().decode('utf-8')}")
        print("Wait, it actually worked? That's a massive W, no cap. I was fully expecting a segfault.")
except urllib.error.URLError as e:
    print(f"Massive L. The request failed. Reason: {e.reason}")
    print("Your server is deadass not running or it already crashed. Typical.")
    sys.exit(1)
except Exception as e:
    print(f"Something else catastrophically failed: {e}")
    print("Nothing matters anyway.")
    sys.exit(1)
