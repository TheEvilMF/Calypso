# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""First inputs for portmap_fuzz.c: whole conversations with fake_router.py's texts, in the form the fuzzer's network reads them.
    python portmap_seeds.py <folder for the corpus>      (also writes <folder>.dict)"""
import os, socket, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fake_router import ERR, OUTSIDE, Router


class R(Router):                      # only its texts: no sockets
    def up(self):
        pass


NONE, PIECES, STAYS, NOBODY, STRANGER, LATE, SECONDS, MORE = 1, 2, 4, 8, 16, 32, 64, 128      # as in portmap_fuzz.c
LATER, SOON, ELSEWHERE, POKED = b"\x00", b"\x01", b"\x50", b"\x0f"                  # between two rounds


def say(b, how=0):
    return bytes([how]) + struct.pack(">H", len(b)) + b


def pcp(result=0, life=7200, out=45000, ip=OUTSIDE):
    return struct.pack(">BBBBII", 2, 0x81, 0, result, life, 5) + bytes(12) + b"\x41" * 12 + b"\x11\0\0\0" + struct.pack(">HH", 45000, out) + bytes(10) + b"\xff\xff" + socket.inet_aton(ip)


def pmp_address():
    return struct.pack(">BBHI", 0, 128, 0, 5) + socket.inet_aton(OUTSIDE)


def pmp_door(life=7200, out=45000):
    return struct.pack(">BBHIHHI", 0, 129, 0, 5, 45000, out, life)


def http(text, status=200, how="length"):
    b = text.encode()
    head = f"HTTP/1.1 {status} OK\r\nContent-Type: text/xml\r\n"
    if how == "length":
        return (head + f"Content-Length: {len(b)}\r\n\r\n").encode() + b
    if how == "close":
        return (head + "\r\n").encode() + b
    if how == "100":
        return b"HTTP/1.1 100 Continue\r\n\r\n" + http(text, status)
    r = (head + "Transfer-Encoding: chunked\r\n\r\n").encode()
    for i in range(0, len(b), 300):
        r += b"%x;a=b\r\n" % len(b[i:i + 300]) + b[i:i + 300] + b"\r\n"
    return r + b"0\r\n\r\n"


def answer(what, x=""):
    return f'<?xml version="1.0"?><s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"><s:Body><u:{what}Response xmlns:u="urn:schemas-upnp-org:service:WANIPConnection:1">{x}</u:{what}Response></s:Body></s:Envelope>'


def fault(n):
    return f'<s:Envelope><s:Body><s:Fault><detail><UPnPError xmlns="urn:schemas-upnp-org:control-1-0"><errorCode>{n}</errorCode><errorDescription>{ERR.get(n, "?")}</errorDescription></UPnPError></detail></s:Fault></s:Body></s:Envelope>'


IP = answer("GetExternalIPAddress", f"<NewExternalIPAddress>{OUTSIDE}</NewExternalIPAddress>")
ENTRY = "<NewInternalPort>45000</NewInternalPort><NewInternalClient>192.168.0.66</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Calypso</NewPortMappingDescription><NewLeaseDuration>7200</NewLeaseDuration>"
OLD = "<NewRemoteHost></NewRemoteHost><NewExternalPort>45007</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>45003</NewInternalPort><NewInternalClient>192.168.0.66</NewInternalClient><NewPortMappingDescription>Calypso</NewPortMappingDescription>"
FOUND = b"HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=120\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\nLOCATION: http://192.168.0.1:5000/rootDesc.xml\r\n\r\n"


def upnp(*after, how="length", sent=0, **o):
    """nobody at port 5351, the search is answered, then the description and what follows"""
    return say(b"", NOBODY) + say(FOUND) + say(http(R("192.168.0.1", 4998, **o).description(), how=how), sent) + b"".join(after)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    add, look, ip = say(http(answer("AddPortMapping"))), say(http(answer("GetSpecificPortMappingEntry", ENTRY))), say(http(IP))
    old, end = say(http(answer("GetGenericPortMappingEntry", OLD))), say(http(fault(713), 500))
    gone, delete, none = say(http(fault(714), 500)), say(http(answer("DeletePortMapping"))), say(b"", NONE)

    def no(n):
        return say(http(fault(n), 500))
    S = {
        "pcp": b"\x03" + say(pcp()) + none + LATER + say(pcp()) + LATER + none + say(pcp(out=45001)) + POKED + say(pcp()) + say(pcp(life=0)),
        "pcp_odd_address": b"\x01" + say(pcp(ip="0.0.0.0")) + none + LATER + say(pcp(ip="127.0.0.1")),
        "pcp_no": b"\x01" + say(pcp(2)) + none + say(pmp_address()) + say(pmp_door()) + LATER + say(pmp_address()) + say(pmp_door()) + say(pmp_door(0)),
        "pmp": b"\x02" + say(struct.pack(">BBHI", 0, 129, 1, 5)) + none + say(pmp_address()) + say(pmp_door()) + ELSEWHERE + say(pmp_door(0)) + say(pcp()) + none + LATER + say(pcp()),
        "pcp_late": b"\x00" + say(pcp(), LATE) + none + say(pcp()) + say(pmp_address()),
        "pmp_only": b"\x00" + none + none + none + say(pmp_address()) + say(pmp_door()) + say(pmp_door(0)),
        "upnp": b"\x03" + upnp(ip, add, look, old, old, end, delete, delete, LATER, ip, look, LATER, ip, gone, add, look, LATER, ip, look, delete),
        "upnp_chunked": b"\x01" + upnp(ip, add, look, end, LATER, ip, look, how="chunked"),
        "upnp_pieces": b"\x00" + upnp(say(http(IP, how="chunked"), PIECES), add, look, end, how="chunked", sent=PIECES),
        "upnp_100": b"\x01" + upnp(say(http(IP, how="100")), add, look, end, how="100"),
        "upnp_close": b"\x00" + upnp(say(http(IP, how="close")), say(http(answer("AddPortMapping"), how="close"), STAYS), look, end, how="close"),
        "upnp_silent": b"\x00" + none + say(FOUND, LATE) + none * 2 + say(http(R("192.168.0.1", 4998).description())) + ip + add + look + end + delete,
        "taken": b"\x01" + upnp(ip, no(718), gone, no(718), look, delete, add, look, end, LATER, ip, look),
        "forever": b"\x01" + upnp(ip, no(725), add, look, end, LATER, ip, gone, add, look),
        "refused": b"\x01" + upnp(ip, no(606), none, none, LATER) + upnp(ip, no(728), none, none),      # (it goes on searching twice after a no)
        "fails": b"\x00" + upnp(ip, *[say(http("<html>no</html>", 500))] * 5, none, none, delete),
        "mute": b"\x00" + upnp(ip, say(b""), say(b""), none, none, delete),
        "urlbase": b"\x00" + upnp(say(http("no", 404)), ip, add, look, end, urlbase="http://192.168.0.1:80/x/", ctl="relative"),
        "dead": b"\x00" + upnp(say(b"", NOBODY), ip, add, look, end, urlbase="http://[::1]:81"),
        "three": b"\x00" + upnp(say(http(answer("GetExternalIPAddress", "<NewExternalIPAddress/>"))), say(http(answer("GetExternalIPAddress", "<NewExternalIPAddress>10.0.0.1</NewExternalIPAddress>"))), ip, add, look, end,
                                 kinds=[("WANIPConnection:1", "/a", None), ("WANPPPConnection:1", "/b?x=1&amp;y=2", None), ("WANIPConnection:2", "/c", None)]),
        "many_services": b"\x00" + upnp(*[say(http(answer("GetExternalIPAddress", "<NewExternalIPAddress/>")))] * 8, add, look, end, kinds=[(f"WAN{'IP' if i % 2 else 'PPP'}Connection:1", f"/ctl/{i}", None) for i in range(12)]),
        "many_descriptions": b"\x00" + say(b"", NOBODY) + b"".join(say(FOUND.replace(b"rootDesc", b"other%d" % i), MORE) for i in range(11)) + say(FOUND) + say(http("no", 404)) * 7 + say(http(R("192.168.0.1", 4998).description())) + ip + add + look + end,
        "endless": b"\x00" + upnp(ip, add, look, end, how="close", sent=MORE),
        "endless_answer": b"\x00" + upnp(say(http(IP), MORE), say(http(answer("AddPortMapping"), how="close"), MORE), look, end),
        "endless_chunks": b"\x00" + upnp(say(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n10\r\n0123456789abcdef\r\n" + b"1\r\nx\r\n" * 40, MORE), add, look, end),
        "theirs": b"\x00" + upnp(ip, add, say(http(answer("GetSpecificPortMappingEntry", ENTRY.replace(".66", ".67")))), add, look, end),
        "renew": b"\x07" + upnp(ip, add, look, end, *[LATER + ip + look] * 5, LATER, ip, look, add, look, LATER, ip, no(718)),
        "moved": b"\x02" + upnp(ip, add, look, end, ELSEWHERE, delete, none, say(pcp()), none, ELSEWHERE, say(pcp(life=0))),
    }
    for k, v in S.items():
        with open(os.path.join(out, k), "wb") as f:
            f.write(v)
    words = ["<service>", "</service>", "<serviceType>", "<controlURL>", "<URLBase>", "urn:schemas-upnp-org:service:WANIPConnection:1", "WANPPPConnection:", "<NewExternalIPAddress>", "<errorCode>718</errorCode>", "<errorCode>725<", "<NewInternalClient>",
             "<NewInternalPort>", "http://", "LOCATION:", "HTTP/1.1 200 OK\r\n", "HTTP/1.1 100 \r\n\r\n", "Content-Length: ", "Transfer-Encoding: chunked\r\n", "\r\n\r\n", "\n\n", "&amp;", "&lt;", "0\r\n\r\n", "FFFFFFF\r\n", "7fffffff", "</", "<x:", "/>", "[", "]", "?", ":99999", ":0/"]
    with open(out.rstrip("/\\") + ".dict", "w") as f:
        for w in words:
            f.write('"' + "".join(c if " " <= c <= "~" and c not in '"\\' else f"\\x{ord(c):02x}" for c in w) + '"\n')
    print(len(S), "conversations")


if __name__ == "__main__":
    main()
