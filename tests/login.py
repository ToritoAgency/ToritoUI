"""Start a server for a test and sign in to it."""
import http.client
import json
import os
import subprocess
import types
import urllib.parse

PASSWORD = "test-password"


def start(command, **options):
    """Return the process and its address; `fragment` holds the key a sign-in gave."""
    environment = dict(os.environ, TORITO_UI_PASSWORD=PASSWORD)
    process = subprocess.Popen(command + ["--port", "0"], stdout=subprocess.PIPE, text=True, env=environment, **options)
    url = urllib.parse.urlsplit(process.stdout.readline().strip())
    connection = http.client.HTTPConnection("127.0.0.1", url.port, timeout=30)
    connection.request("POST", "/api/login", json.dumps({"password": PASSWORD}), {"Content-Type": "application/json"})
    key = json.loads(connection.getresponse().read())["key"]
    connection.close()
    address = types.SimpleNamespace(port=url.port, netloc=url.netloc, hostname=url.hostname, fragment=key)
    return process, address
