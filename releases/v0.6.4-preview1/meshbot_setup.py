#!/usr/bin/env python3
"""APRSPH MeshBot v0.6.4-dev1/dev2 USB provisioning. Requires pyserial."""
import argparse
import getpass
import json
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

ORIGIN = 'https://aprsph.net'
URL = ORIGIN + '/meshbridge/login/redeem'
PREFIX = b'MBSETUP1 '

class SetupError(Exception):
    pass

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None

def valid_wifi(ssid, password):
    s, p = ssid.encode('utf-8'), password.encode('utf-8')
    return (1 <= len(s) <= 32 and (not p or 8 <= len(p) <= 63)
            and all(c >= 32 and c != 127 for c in s + p))

def make_record(data, ssid, password):
    if not isinstance(data, dict) or data.get('active') is not False:
        raise SetupError('Unexpected response: expected a staged credential.')
    fields = [('gateway_id', r'gw-[0-9a-f]{16}'), ('mesh_id', r'[a-z0-9_-]{1,48}'), ('api_key', r'[0-9a-f]{64}')]
    for name, pattern in fields:
        if not isinstance(data.get(name), str) or not re.fullmatch(pattern, data[name]):
            raise SetupError('Invalid gateway configuration from server.')
    if not valid_wifi(ssid, password):
        raise SetupError('Invalid Wi-Fi settings.')
    line = 'MBSETUP1 PUT ' + ' '.join(v.encode('utf-8').hex() for v in [data['gateway_id'], data['mesh_id'], data['api_key'], ssid, password])
    if len(line) >= 511:
        raise SetupError('Configuration exceeds firmware limit.')
    return line

def redeem(code):
    req = urllib.request.Request(URL, data=urllib.parse.urlencode({'code':code}).encode(), headers={'Origin':ORIGIN,'Content-Type':'application/x-www-form-urlencoded','Accept':'application/json','Cache-Control':'no-store'}, method='POST')
    try:
        with urllib.request.build_opener(NoRedirect()).open(req, timeout=12) as r:
            raw = r.read(4097)
            if len(raw)>4096:
                raise SetupError('Unexpected response size.')
            return json.loads(raw)
    except urllib.error.HTTPError as e:
        raise SetupError('Setup code redemption failed (HTTP %d). Generate a fresh code if needed.' % e.code) from None
    except (OSError, ValueError):
        raise SetupError('HTTPS request failed or returned invalid data. Check connectivity; a fresh code may be required.') from None

def command(port, line, timeout=3):
    port.write(line.encode('ascii') + b'\n')
    port.flush()
    deadline = time.monotonic()+timeout
    buf = bytearray()
    while time.monotonic()<deadline:
        chunk = port.read(1)
        if not chunk:
            continue
        if chunk == b'\n':
            response = bytes(buf).strip(b'\r ')
            buf.clear()
            if response.startswith(PREFIX):
                return response.decode('ascii', errors='replace')
        elif len(buf)<4096:
            buf.extend(chunk)
        else:
            buf.clear()
    raise SetupError('No USB setup response. Reset the spare device and retry within the 12-second boot window.')

def handshake(port):
    for _ in range(3):
        try:
            if command(port,'MBSETUP1 HELLO',1.6)=='MBSETUP1 READY STAGED':
                return
        except SetupError:
            pass
    raise SetupError('No staged setup handshake. Confirm v0.6.4-dev1 or dev2 is installed on the spare device; reset and retry.')

def run(args):
    import serial
    if args.list:
        from serial.tools import list_ports
        for p in list_ports.comports():
            print(p.device, p.description)
        return
    if not args.port:
        raise SetupError('Specify --port or use --list to find it.')
    if not args.status:
        print('Use a spare Heltec. Dev2 can check in after rebooting in gateway mode; bridge TX is disabled.')
        ssid=input('Wi-Fi SSID: ')
        password=getpass.getpass('Wi-Fi password (blank for open network): ')
        if not valid_wifi(ssid,password):
            raise SetupError('SSID must be 1–32 bytes; password 8–63 bytes or blank; no control characters.')
        code=''.join(getpass.getpass('Fresh eight-digit setup code: ').split())
        if not re.fullmatch(r'[0-9]{8}',code):
            raise SetupError('Enter exactly eight digits.')
    with serial.Serial(port=args.port, baudrate=115200, timeout=.15, write_timeout=3) as port:
        print('Checking USB setup protocol...')
        handshake(port)
        print('USB handshake OK.')
        try:
            if not args.status:
                data=redeem(code)
                line=make_record(data,ssid,password)
                print('Staged credentials retrieved for mesh:',data['mesh_id'])
                if command(port,line,6)!='MBSETUP1 SAVED STAGED':
                    raise SetupError('Device did not confirm storage. Generate a new code before retrying.')
                print('Configuration saved and read-back verified by device.')
            result=command(port,'MBSETUP1 STATUS')
            if result=='MBSETUP1 STORED STAGED':
                print('STORED STAGED: configuration present. Dev2 can check in after rebooting in gateway mode; bridge TX is disabled.')
            elif result=='MBSETUP1 EMPTY' and args.status:
                print('EMPTY: no staged configuration stored.')
            else:
                raise SetupError('Device did not confirm stored configuration.')
        finally:
            try: command(port,'MBSETUP1 EXIT',1)
            except (SetupError,OSError): pass

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port',help='USB serial port, e.g. /dev/cu.usbmodem14101 or COM3')
    p.add_argument('--status',action='store_true',help='Read storage status without redeeming a code')
    p.add_argument('--list',action='store_true',help='List available serial ports')
    try: run(p.parse_args())
    except KeyboardInterrupt: sys.exit('\nCancelled.')
    except ImportError: sys.exit('Install pyserial in your existing Python environment.')
    except SetupError as e: sys.exit('STOP: '+str(e))
    except OSError: sys.exit('STOP: serial connection failed. Close Miniterm and check port; if the code was redeemed, generate a new one.')

if __name__=='__main__': main()
