import http.client
import json
import subprocess
import sys

from login import start

p, url = start([sys.argv[1]], stderr=subprocess.PIPE)
try:
    assert url.hostname == '127.0.0.1' and len(url.fragment) == 64
    host = url.netloc
    def request(method, path, headers=None, body=None):
        c = http.client.HTTPConnection('127.0.0.1', url.port, timeout=10)
        c.request(method, path, body=body, headers=headers or {})
        r = c.getresponse()
        data = r.read()
        c.close()
        return r.status, data
    auth = {'X-Torito-Token': url.fragment}
    # Inspect the kernel's listening sockets for this port, including IPv6.
    port_hex = f'{url.port:04X}'
    listeners = []
    for table in ('/proc/net/tcp', '/proc/net/tcp6'):
        with open(table) as sockets:
            for line in list(sockets)[1:]:
                fields = line.split()
                address, port = fields[1].split(':')
                if port == port_hex and fields[3] == '0A':
                    listeners.append((table, address))
    assert listeners == [('/proc/net/tcp', '0100007F')], listeners
    assert request('POST', '/api/login', {}, b'{"password": "wrong-password"}')[0] == 401
    assert request('POST', '/api/login', {'Origin':'http://evil.test'}, b'{}')[0] == 403
    assert request('POST', '/api/login', {'Host':'evil.test'}, b'{}')[0] == 403
    assert request('GET', '/api/status', {**auth, 'Host':f'localhost:{url.port}'})[0] == 200
    assert request('POST', '/api/debugger')[0] == 401
    assert request('POST', '/api/debugger', {**auth, 'Host':'evil.test'}, b'{}')[0] == 403
    assert request('POST', '/api/debugger', {**auth, 'Origin':'http://evil.test'}, b'{}')[0] == 403
    assert request('POST', '/api/breakpoints')[0] == 401
    assert request('POST', '/api/breakpoints', {**auth, 'Host':'evil.test'})[0] == 403
    assert request('POST', '/api/breakpoints', {**auth, 'Origin':'http://evil.test'})[0] == 403
    assert request('POST', '/api/breakpoints', auth, b'{}')[0] == 400
    for path in ['/api/artifacts', '/api/artifacts/1']:
        assert request('GET', path)[0] == 401
        assert request('GET', path, {**auth, 'Host':'evil.test'})[0] == 403
        assert request('GET', path, {**auth, 'Origin':'http://evil.test'})[0] == 403
    assert request('GET', '/api/status')[0] == 401
    assert request('GET', '/api/status', {'X-Torito-Token': 'wrong'})[0] == 401
    assert request('GET', '/api/status', auth)[0] == 200
    assert request('GET', '/api/events')[0] == 401
    assert request('GET', '/api/status', {**auth, 'Host':'evil.test'})[0] == 403
    assert request('GET', '/api/status', {**auth, 'Origin':'http://evil.test'})[0] == 403
    assert request('POST', '/api/session', {**auth, 'Origin':'http://' + host})[0] == 200
    assert request('POST', '/api/load', {**auth, 'Content-Type':'application/octet-stream'}, b'x' * (32 * 1024 * 1024 + 1))[0] == 413
    assert request('POST', '/api/load', {**auth, 'Content-Type':'multipart/form-data; boundary=x'}, b'--x\r\nContent-Disposition: form-data; name="binary"; filename="bad.exe"\r\n\r\nnot a PE\r\n--x--\r\n')[0] == 400
finally:
    p.terminate()
    p.wait(timeout=20)
