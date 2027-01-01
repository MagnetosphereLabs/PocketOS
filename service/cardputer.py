"""PocketOS communications. Private configuration, independent SQLite store.

The factory adds only the /cardputer blueprint. A single process on this host
owns the private loopback websocket listener via flock, even with preloading.
Devices use no cookies. The isolated web console uses a separate server-side session.
"""
from __future__ import annotations
import asyncio
import base64
import contextlib
import fcntl
import hashlib
import hmac
import ipaddress
import logging
import os
from pathlib import Path
import re
import secrets
import sqlite3
import struct
import threading
import time
from collections import deque
from concurrent.futures import ThreadPoolExecutor
from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec

# Keep source distributions empty. The admin sets the initial invitation.
# Optional bootstrap for existing private hosts and offline fixtures only.
INVITE_CODE = ""
DEVICE_ROUTES=("register","challenge","session","profile","search","contacts","sync","messages","media","calls")
PRIVATE_PORT = 37866
DATA = Path(__file__).resolve().parent / ".cardputer-private"
HOST = "mglabs.dev"
LOG = logging.getLogger("cardputer")
# Never enable frame dumps on this listener.
_WIRE_LOG = logging.Logger("cardputer.protocol")
_WIRE_LOG.addHandler(logging.NullHandler())
_WIRE_LOG.disabled = True

(REGISTER, RENAME, SEARCH, REQUEST, ACCEPT, DENY, REMOVE, TEXT, VOICE,
 MAIL, READ, CALL, RING, ANSWER, END, DOWNLOAD, HISTORY, TYPING,
 BLOCK, UNBLOCK, BLOCKS) = range(21)
BLOCK_PAGE = 6
(OK, ERROR, PROFILE, FRIEND, FOUND, INCOMING, OUTGOING, REMOVED, MESSAGE,
 DELIVERED, SEEN, CALLING, OFFER, RINGING, ACTIVE, ENDED, MISSED,
 QUALITY, DOWNLOADED) = range(19)
KEY, UPLOAD, AUDIO, ACK, SYNC, READY, EVENT, DRAIN, PULSE, PREKEY, HELLO, HINT = range(32, 44)
WIRE = struct.Struct("<BBIIIIIB")
U = struct.Struct("<I")
NAME = re.compile("[A-Za-z0-9_]{1,20}", re.ASCII)
PUB, CHUNK, CAP = 130, 1296, 1800
CLOCK = lambda: int(time.time())
SCHEMA = """
CREATE TABLE IF NOT EXISTS member(
 id INTEGER PRIMARY KEY AUTOINCREMENT,name TEXT COLLATE NOCASE UNIQUE NOT NULL,
 pub BLOB UNIQUE NOT NULL, disabled INTEGER NOT NULL DEFAULT 0);
CREATE TABLE IF NOT EXISTS challenge(nonce BLOB PRIMARY KEY, deadline INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS ticket(digest BLOB PRIMARY KEY, uid INTEGER UNIQUE, deadline INTEGER);
CREATE TABLE IF NOT EXISTS budget(k TEXT PRIMARY KEY,n INTEGER,deadline INTEGER);
CREATE TABLE IF NOT EXISTS friend(a INTEGER,b INTEGER,accepted INTEGER,PRIMARY KEY(a,b));
-- Directional. Names can change or be reused, AUTOINCREMENT member IDs cannot.
CREATE TABLE IF NOT EXISTS pocket_block(
 id INTEGER PRIMARY KEY, owner INTEGER NOT NULL, peer INTEGER NOT NULL,
 UNIQUE(owner,peer), CHECK(owner!=peer));
CREATE INDEX IF NOT EXISTS block_list ON pocket_block(owner,id DESC);
CREATE INDEX IF NOT EXISTS block_target ON pocket_block(peer);
CREATE TABLE IF NOT EXISTS pocket_request_wait(
 sender INTEGER NOT NULL, recipient INTEGER NOT NULL, deadline INTEGER NOT NULL,
 withdrawn INTEGER NOT NULL, PRIMARY KEY(sender,recipient)) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS request_expiry ON pocket_request_wait(deadline);
CREATE TABLE IF NOT EXISTS msg(
 id INTEGER PRIMARY KEY AUTOINCREMENT, a INTEGER,b INTEGER, local INTEGER, kind INTEGER,
 at INTEGER, data BLOB, receipt INTEGER DEFAULT 0, UNIQUE(a,local));
CREATE INDEX IF NOT EXISTS thread ON msg(a,b,id);
CREATE TABLE IF NOT EXISTS chunk(a INTEGER,b INTEGER,local INTEGER,kind INTEGER,
 off INTEGER,at INTEGER,data BLOB,committed INTEGER DEFAULT 0,PRIMARY KEY(a,local,off));
CREATE INDEX IF NOT EXISTS house ON chunk(committed,at);
CREATE INDEX IF NOT EXISTS pending ON chunk(a,committed);
CREATE TABLE IF NOT EXISTS event(
 id INTEGER PRIMARY KEY AUTOINCREMENT,uid INTEGER,mid INTEGER,packet BLOB);
CREATE INDEX IF NOT EXISTS inbox ON event(uid,id);
-- Only the owner receives its sealed backup of the *current* inbox key.
-- An ACK trades the temporary delivery point for an owner-only history key.
CREATE TABLE IF NOT EXISTS inbox_key(
 uid INTEGER PRIMARY KEY, generation INTEGER, signed BLOB, sealed BLOB,
 created INTEGER, used INTEGER);
CREATE TABLE IF NOT EXISTS envelopes(
 mid INTEGER PRIMARY KEY, sender BLOB NOT NULL, recipient BLOB NOT NULL);
CREATE INDEX IF NOT EXISTS inbox_members ON msg(b,id);
CREATE INDEX IF NOT EXISTS pending_media ON chunk(b,committed,at);
CREATE TABLE IF NOT EXISTS phone(
 id INTEGER PRIMARY KEY AUTOINCREMENT,a INTEGER,b INTEGER,state TEXT,deadline INTEGER);
"""
# Independent of the website's own account system. Store no plaintext invite,
# admin password, cookie, device secret or conversation content in these tables.
SCHEMA += """
CREATE TABLE IF NOT EXISTS pocket_invite(
 generation INTEGER PRIMARY KEY AUTOINCREMENT,salt BLOB NOT NULL,digest BLOB NOT NULL,
 created INTEGER NOT NULL,label TEXT NOT NULL DEFAULT '');
CREATE TABLE IF NOT EXISTS pocket_retired(
 generation INTEGER PRIMARY KEY,label TEXT NOT NULL,created INTEGER NOT NULL,renew INTEGER NOT NULL);
-- A legacy user has the first grant. No explicit invitation is required for
-- these accounts during initial setup, even before the first code is set.
CREATE VIEW IF NOT EXISTS pocket_valid AS
 SELECT generation FROM pocket_invite UNION ALL
 SELECT generation FROM pocket_retired WHERE renew=0 UNION ALL
 SELECT 1 WHERE NOT EXISTS(SELECT 1 FROM pocket_invite)
            AND NOT EXISTS(SELECT 1 FROM pocket_retired);
CREATE TABLE IF NOT EXISTS pocket_grant(uid INTEGER PRIMARY KEY,generation INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS pocket_ban(ip TEXT PRIMARY KEY,at INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS pocket_admin(
 digest BLOB PRIMARY KEY,created INTEGER NOT NULL,seen INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS pocket_failure(at INTEGER NOT NULL,ip TEXT NOT NULL,subnet TEXT NOT NULL);
CREATE INDEX IF NOT EXISTS login_by_ip ON pocket_failure(ip,at);
CREATE INDEX IF NOT EXISTS login_by_net ON pocket_failure(subnet,at);
CREATE INDEX IF NOT EXISTS login_by_time ON pocket_failure(at);
CREATE INDEX IF NOT EXISTS budget_expiration ON budget(deadline);
CREATE TABLE IF NOT EXISTS pocket_presence(uid INTEGER PRIMARY KEY,ip TEXT NOT NULL,seen INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS pocket_activity(
 day INTEGER,uid INTEGER,ip TEXT,kind TEXT,n INTEGER NOT NULL,at INTEGER NOT NULL,
 PRIMARY KEY(day,uid,ip,kind)) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS activity_by_user ON pocket_activity(uid,day);
-- Installation statistics have no account key, address, version or event log.
CREATE TABLE IF NOT EXISTS pocket_install(
 digest BLOB PRIMARY KEY,last_minute INTEGER NOT NULL) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS pocket_recent_install ON pocket_install(last_minute);
CREATE TABLE IF NOT EXISTS pocket_growth(
 month INTEGER PRIMARY KEY,added INTEGER NOT NULL,online INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS pocket_housekeeping(id INTEGER PRIMARY KEY,deadline INTEGER);
"""
DAY=86400
DECLINED_WAIT=7*DAY
WITHDRAWN_WAIT=3600
ADMIN_PATH="/cardputer/admin"
COOKIE="pocket_admin"
# Rolling failed-password windows, all workers combined. Correct logins
# consume normal route capacity but never reset these counters.
LOGIN_WINDOWS=(300,3600,DAY,7*DAY,30*DAY)
LOGIN_LIMITS=(("ip",(5,10,18,30,50)),("subnet",(12,30,60,120,200)),("all",(40,120,300,900,2000)))
# A sleeping device can check every minute. Allow three such devices
# (129,600 joins in 30 days) even if they all need a full signed login on
# every check. Failed invites and failed admin credentials are independent.
# Live audio frames never count as new requests.
ROUTE_WINDOWS=(1,60,3600,DAY,7*DAY,30*DAY)
ROUTE_LIMITS={
    "admin":(12,120,900,3600,14000,42000),
    # Global ceiling for unlinked reports. An IP-specific burst and refill
    # gate runs in Nginx before it strips all original request headers.
    "count":(50,1500,20000,350000,2200000,9000000),
    "entry":(36,120,900,18000,120000,520000),
    "device":(80,2400,30000,100000,500000,1800000),
    "live":(20,180,900,12000,80000,320000),
    "other":(6,40,180,600,1800,4500),
}
OPERATIONS={RENAME:"profile", SEARCH:"search", REQUEST:"contacts", ACCEPT:"contacts",
            BLOCK:"contacts",UNBLOCK:"contacts",
            DENY:"contacts",REMOVE:"contacts",TEXT:"messages",VOICE:"voice",MAIL:"voice",
            READ:"reads",CALL:"calls",ANSWER:"calls",HISTORY:"history"}
CATEGORIES=frozenset(OPERATIONS.values())|{"signin"}

def _server_secret():
    secret=os.environ.get("CARDPUTER_ADMIN_PASSWORD","").encode()
    if not 24<=len(secret)<=1024 or secret.strip()!=secret or secret==b"REPLACE_WITH_YOUR_PRIVATE_RANDOM_PASSWORD":
        raise Problem("Administration is not configured",503)
    return secret

def _admin_digest(secret,token):
    return hmac.digest(secret,b"PocketOS admin 1\0"+token.encode(),"sha256")

def _csrf(token):
    return hmac.digest(token.encode(),b"PocketOS admin requests","sha256").hex()

def _ip_block(ip):
    try:
        a=ipaddress.ip_address(ip)
        return str(ipaddress.ip_network((a,24 if a.version==4 else 64),strict=False))
    except ValueError:
        return ip

def _invites(c):
    return c.execute("SELECT generation,salt,digest,created FROM pocket_invite ORDER BY generation DESC").fetchall()

def _hash_invite(code,salt):
    return hashlib.scrypt(code,salt=salt,n=1<<14,r=8,p=1,dklen=32)

def _match_invite(rows,code):
    # One scrypt operation per distinct salt, usually one per installation.
    computed={}
    matched=0
    for generation,salt,digest,_ in rows:
        if salt not in computed:computed[salt]=_hash_invite(code,salt)
        if hmac.compare_digest(digest,computed[salt]):matched=generation
    return matched

def _valid_grant(c,uid):
    return c.execute("""SELECT EXISTS(SELECT 1 FROM pocket_valid WHERE generation=COALESCE(
            (SELECT generation FROM pocket_grant WHERE uid=?),1))""",(uid,)).fetchone()[0]

def _ban_check(c,ip):
    if c.execute("SELECT 1 FROM pocket_ban WHERE ip=?",(ip,)).fetchone():
        raise Problem("IP blocked",403)

def _touch(c,uid,ip,kind=None):
    now=CLOCK()
    c.execute("""INSERT INTO pocket_presence VALUES(?,?,?) ON CONFLICT(uid) DO UPDATE
        SET seen=excluded.seen,ip=excluded.ip WHERE ip!=excluded.ip OR seen<=excluded.seen-30""",(uid,ip,now))
    if kind:
        c.execute("""INSERT INTO pocket_activity VALUES(?,?,?,?,1,?)
            ON CONFLICT(day,uid,ip,kind) DO UPDATE SET n=n+1,at=excluded.at""",(now//DAY,uid,ip,kind,now))

def _cleanup(c,now):
    if not c.execute("""INSERT INTO pocket_housekeeping VALUES(1,?)
             ON CONFLICT(id) DO UPDATE SET deadline=excluded.deadline WHERE deadline<=?""",(now+300,now)).rowcount:
        return
    c.execute("DELETE FROM budget WHERE deadline<=?",(now,))
    c.execute("DELETE FROM pocket_admin WHERE created<=? OR seen<=?",(now-8*3600,now-1800))
    c.execute("DELETE FROM pocket_failure WHERE at<=?",(now-30*DAY,))
    c.execute("DELETE FROM pocket_activity WHERE day<?",(now//DAY-29,))
    c.execute("DELETE FROM pocket_request_wait WHERE deadline<=?",(now,))

def _login_wait(c,ip,now):
    wait=0
    for name,limits in LOGIN_LIMITS:
        where,params={"ip":("ip=? AND ",(ip,)), "subnet":("subnet=? AND ",(_ip_block(ip),)),
                      "all":("",())}[name]
        recent=c.execute("SELECT at FROM pocket_failure WHERE "+where+
                         "at>? ORDER BY at DESC LIMIT ?",(*params,now-30*DAY,limits[-1])).fetchall()
        for window,n in zip(LOGIN_WINDOWS,limits):
            if len(recent)>=n:
                wait=max(wait,recent[n-1][0]+window-now)
    return wait

def _credential(c,ip,username,password,secret):
    now=CLOCK()
    wait=_login_wait(c,ip,now)
    if wait:raise Problem("Too many attempts. Please wait.",429,wait)
    user=username.encode(errors="replace") if isinstance(username,str) else b""
    pwd=password.encode(errors="surrogatepass") if isinstance(password,str) else b""
    valid=hmac.compare_digest(user,b"admin") & hmac.compare_digest(hashlib.sha256(pwd).digest(),hashlib.sha256(secret).digest())
    if not valid:
        c.execute("INSERT INTO pocket_failure VALUES(?,?,?)",(now,ip,_ip_block(ip)))
        wait=_login_wait(c,ip,now)
        # No operation has run yet. Persist the failed check across all workers.
        c.commit()
        if wait:raise Problem("Too many attempts. Please wait.",429,wait)
        raise Problem("Incorrect username or password",403)

def _session(c,token,secret):
    if not re.fullmatch("[a-f0-9]{64}",token):
        raise Problem("Sign in to continue",401)
    digest=_admin_digest(secret,token)
    now=CLOCK()
    row=c.execute("SELECT created,seen FROM pocket_admin WHERE digest=?",(digest,)).fetchone()
    if not row or row[0]<=now-8*3600 or row[1]<=now-1800:
        raise Problem("Sign in to continue",401)
    if row[1]<=now-30:c.execute("UPDATE pocket_admin SET seen=? WHERE digest=?",(now,digest))
    return digest

def _delete_account(c,uid):
    # Delete both directions, including deliveries already queued for other
    # users. A Pocket event's binary peer field is bytes 2..5, little endian.
    c.execute("PRAGMA secure_delete=ON")
    ids="SELECT id FROM msg WHERE a=? OR b=?"
    c.execute("DELETE FROM event WHERE uid=? OR substr(packet,3,4)=? OR mid IN ("+ids+")",
              (uid,U.pack(uid),uid,uid))
    c.execute("DELETE FROM envelopes WHERE mid IN ("+ids+")",(uid,uid))
    c.execute("DELETE FROM pocket_block WHERE owner=? OR peer=?",(uid,uid))
    c.execute("DELETE FROM pocket_request_wait WHERE sender=? OR recipient=?",(uid,uid))
    for table in ("chunk","msg","friend","phone"):
        c.execute("DELETE FROM "+table+" WHERE a=? OR b=?",(uid,uid))
    for table in ("ticket","inbox_key","pocket_grant","pocket_presence","pocket_activity"):
        c.execute("DELETE FROM "+table+" WHERE uid=?",(uid,))
    c.execute("DELETE FROM budget WHERE k GLOB ?",("u%d.*"%uid,))
    c.execute("DELETE FROM member WHERE id=?",(uid,))

def _revoke(c):
    # No ticket may outlive its invitation. A denied reconnect triggers the
    # ordinary signed /session exchange, which can request reauthorization.
    c.execute("""DELETE FROM ticket WHERE NOT EXISTS(SELECT 1 FROM member m WHERE m.id=ticket.uid AND m.disabled=0)
        OR (COALESCE(
         (SELECT generation FROM pocket_grant g WHERE g.uid=ticket.uid),1)
          NOT IN (SELECT generation FROM pocket_valid))""")


class Problem(Exception):
    def __init__(self, label="Invalid request", status=400, retry=0):
        super().__init__(label)
        self.status, self.retry = status, retry

def packet(k=OK, op=0, peer=0, i=0, local=0, name="", data=b"", aux=0, stamp=None):
    name = name.encode("ascii")
    if isinstance(data,str):
        data=data.encode("utf8")
    return WIRE.pack(k,op,peer,i,local,CLOCK() if stamp is None else stamp,
                     aux,len(name)) + name + data

def unpack(raw):
    if type(raw) is not bytes or not WIRE.size<=len(raw)<=CAP:
        raise Problem()
    k,op,p,i,l,t,aux,size = WIRE.unpack_from(raw)
    if size>20 or len(raw)<WIRE.size+size or op>BLOCKS:
        raise Problem()
    name=raw[WIRE.size:WIRE.size+size]
    if name and not NAME.fullmatch(name.decode('ascii','replace')):
        raise Problem("Use letters, digits or _")
    return k,op,p,i,l,t,aux,name.decode('ascii'),raw[WIRE.size+size:]

def error(e, raw=b""):
    try:
        _,op,p,i,l,*_=unpack(raw)
    except Problem:
        op,p,i,l=0,0,0,0
    return packet(ERROR,op,p,i,l,data=str(e),aux=e.retry)

def key_hash(pub):
    return hashlib.sha256(pub).hexdigest()

def _pub(data):
    try:
        if len(data)!=65 or data[0]!=4:
            raise ValueError
        return ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),data)
    except ValueError:
        raise Problem("Invalid identity") from None

def clientIP(value):
    try:
        addr=ipaddress.ip_address(value)
        if getattr(addr,"scope_id",None):return "unknown"
        return str(getattr(addr,"ipv4_mapped",None) or addr)
    except (ValueError, TypeError):
        return "unknown"

def _month(seconds):
    t=time.gmtime(seconds)
    return t.tm_year*100+t.tm_mon

def _stats(c,now):
    # All these figures are independent of any search and of each other.
    # "Active" means a real social operation rather than a background login.
    current=_month(now)
    minute=now//60
    def seen(minutes):
        return c.execute("SELECT count(*) FROM pocket_install WHERE last_minute>?",
                         (minute-minutes,)).fetchone()[0]
    history=[dict(month=m,added=a,online=o) for m,a,o in
             c.execute("SELECT month,added,online FROM pocket_growth ORDER BY month DESC LIMIT 12")]
    total=c.execute("SELECT coalesce(sum(added),0) FROM pocket_growth").fetchone()[0]
    eligible=""" FROM member m LEFT JOIN pocket_grant g ON g.uid=m.id
                 WHERE m.disabled=0 AND coalesce(g.generation,1) IN (SELECT generation FROM pocket_valid) """
    connected=c.execute("SELECT count(*)"+eligible+"""AND EXISTS(SELECT 1 FROM pocket_presence p
                       WHERE p.uid=m.id AND p.seen>?)""",(now-30*DAY,)).fetchone()[0]
    active=c.execute("SELECT count(*)"+eligible+"""AND EXISTS(SELECT 1 FROM pocket_activity a
                  WHERE a.uid=m.id AND a.day>=? AND a.kind NOT IN ('signin','history'))""",
                  (now//DAY-29,)).fetchone()[0]
    return dict(installs=total,hour=seen(60),month=seen(30*1440),current=current,
                history=history,connected=connected,active=active)

class Store:
    def __init__(self, path=None):
        self.directory=Path(path or DATA)
        self.directory.mkdir(mode=0o700,parents=True,exist_ok=True)
        if self.directory.is_symlink() or self.directory.stat().st_mode & 0o077:
            raise RuntimeError("Cardputer data directory must be private (0700)")
        self.path=self.directory / "pocket.sqlite"
        with self.tx() as c:
            c.executescript(SCHEMA)

    @contextlib.contextmanager
    def tx(self):
        # Autocommit explicit transactions. Rollback journal also works on
        # distributions that still ship a pre-fix WAL implementation.
        c=sqlite3.connect(self.path,timeout=3,isolation_level=None)
        try:
            c.execute("BEGIN IMMEDIATE")
            yield c
            if c.in_transaction:c.commit()
        finally:
            c.close()

    def gate(self,ip,route):
        scope=(route if route in ("admin","count") else "entry" if route in ("challenge","session","register")
               else "live" if route=="live" else "device" if route in DEVICE_ROUTES else "other")
        now=CLOCK()
        with self.tx() as c:
            _cleanup(c,now)
            if scope=="count":ip="aggregate"
            elif scope!="admin":_ban_check(c,ip)
            # Bound the number of keys even if paths or query strings vary.
            for seconds,cap in zip(ROUTE_WINDOWS,ROUTE_LIMITS[scope]):
                self.budget(c,f"http:{scope}:{ip}:{seconds}",cap,seconds)
            if scope in ("entry","device"):
                self.budget(c,f"route:{route}:{ip}",600 if scope=="entry" else 1800,60)

    def count_install(self,raw):
        """Only the 17-byte report crosses this boundary. No call context."""
        if len(raw)!=17 or raw[0]!=1 or not any(raw[1:]):raise Problem()
        tag=hashlib.sha256(b"PocketOS install v1\0"+raw[1:]).digest()
        with self.tx() as c:
            now=CLOCK()//60
            old=c.execute("SELECT last_minute FROM pocket_install WHERE digest=?",(tag,)).fetchone()
            if old and old[0]>=now:return
            month=_month(now*60)
            if not old or _month(old[0]*60)!=month:
                c.execute("""INSERT INTO pocket_growth VALUES(?,?,1) ON CONFLICT(month)
                      DO UPDATE SET added=added+excluded.added,online=online+1""",(month,int(not old)))
            c.execute("INSERT OR REPLACE INTO pocket_install VALUES(?,?)",(tag,now))

    def live_policy(self,online,update):
        """Batch ongoing authorization once per relay tick. Never run per frame."""
        if not online:return set()
        with self.tx() as c:
            denied={r[0] for r in c.execute("SELECT ip FROM pocket_ban")}
            grants={r[0] for r in c.execute("SELECT generation FROM pocket_valid")}
            allowed=set()
            items=list(online)
            for n in range(0,len(items),400):
                group=items[n:n+400]
                sql="""SELECT m.id,COALESCE(g.generation,1) FROM member m
                    LEFT JOIN pocket_grant g ON g.uid=m.id WHERE m.disabled=0 AND m.id IN ("""+",".join("?"*len(group))+")"
                for uid,generation in c.execute(sql,group):
                    if online[uid] in denied or generation not in grants:continue
                    allowed.add(uid)
                    if update:_touch(c,uid,online[uid])
            return set(online)-allowed

    def auth(self,token,ip=None):
        if not re.fullmatch("[0-9a-f]{64}",token):
            raise Problem("Please reconnect",401)
        with self.tx() as c:
            r=c.execute("SELECT uid FROM ticket JOIN member ON member.id=ticket.uid WHERE digest=? AND deadline>? AND disabled=0",
                        (hashlib.sha256(token.encode()).digest(),CLOCK())).fetchone()
            if not r: raise Problem("Please reconnect",401)
            if not _valid_grant(c,r[0]):raise Problem("Please reconnect",401)
            if ip:
                _ban_check(c,ip)
                _touch(c,r[0],ip)
            return r[0]

    @staticmethod
    def budget(c,key,maximum,span,increment=True):
        now=CLOCK()
        r=c.execute("SELECT n,deadline FROM budget WHERE k=?",(key,)).fetchone()
        n,end=r if r and r[1]>now else (0,now+span)
        if n>=maximum:
            raise Problem("Rate limited",429,end-now)
        if increment:
            c.execute("INSERT OR REPLACE INTO budget VALUES(?,?,?)",(key,n+1,end))

    @staticmethod
    def _invite_pool(c,reserve=True,refund=None):
        # One global slot returns every 3 seconds. The deadline is when all
        # slots are free. n counts net reservations since the last full refill,
        # so deadline - n*step identifies that cycle even across workers.
        capacity,step=1200,3
        if refund is not None:
            # A slow check must never refund a later refill cycle.
            c.execute("""UPDATE budget SET n=n-1,deadline=deadline-?
                         WHERE k='invite:global' AND n>0 AND deadline-n*?=?""",
                      (step,step,refund))
            return
        now=CLOCK()
        row=c.execute("SELECT n,deadline FROM budget WHERE k='invite:global'").fetchone()
        n,full=row if row and row[1]>now else (0,now)
        # An old hourly window can owe at most one interval per failure.
        full=min(full,now+n*step)
        wait=full+step-now-capacity*step
        if wait>0:raise Problem("Rate limited",429,wait)
        if reserve:
            c.execute("INSERT OR REPLACE INTO budget VALUES('invite:global',?,?)",(n+1,full+step))
            return full-n*step

    def limit(self,key,n,interval,user=None):
        with self.tx() as c:
            if user is not None:self.account(c,user)
            self.budget(c,key,n,interval)

    def challenge(self,ip):
        self.limit("proof:"+ip,60,60)
        nonce=secrets.token_bytes(32)
        now=CLOCK()
        with self.tx() as c:
            for table in ("budget","challenge","ticket"):
                c.execute("DELETE FROM "+table+" WHERE deadline<=?",(now,))
            c.execute("DELETE FROM chunk WHERE committed=0 AND at<?",(now-86400,))
            c.execute("DELETE FROM phone WHERE state='closed' AND deadline<?",(now-86400,))
            c.execute("INSERT INTO challenge VALUES(?,?)",(nonce,now+60))
        return nonce

    def signin(self,ip,raw,register):
        # public signing point || public agreement point || nonce ||
        # username-size || username || invite-size || invite || DER signature
        if len(raw)<PUB+32+2 or len(raw)>PUB+32+2+20+128+72:raise Problem()
        pub=raw[:PUB]; nonce=raw[PUB:PUB+32]
        n=raw[PUB+32]; pos=PUB+33+n
        if n>20 or pos>=len(raw):raise Problem()
        name=raw[PUB+33:pos].decode("ascii","replace")
        s=raw[pos]; end=pos+1+s
        if s>128 or not 8<=len(raw)-end<=72:raise Problem()
        if register and n and not NAME.fullmatch(name):
            raise Problem("Use letters, digits or _")
        if not register and (n or s):raise Problem()
        with self.tx() as c:
            _ban_check(c,ip)
            if not c.execute("DELETE FROM challenge WHERE nonce=? AND deadline>?",(nonce,CLOCK())).rowcount:
                raise Problem("Challenge expired",401)
        _pub(pub[65:])
        try:
            _pub(pub[:65]).verify(raw[end:],HOST.encode("ascii")+b"/cardputer/"+(b"register" if register else b"session")+raw[:end],ec.ECDSA(hashes.SHA256()))
        except InvalidSignature:
            raise Problem("Invalid signature",401) from None
        if register:
            # One reservation per attempt serializes concurrent workers. Only
            # failures remain charged. Keep the original 10/day IP cap.
            limits=(("invite:"+ip,10,DAY),("month:"+ip,200,30*DAY),
                    ("invite-week:"+ip,45,7*DAY))
            with self.tx() as c:
                for k,cap,span in limits:self.budget(c,k,cap,span)
                cycle=self._invite_pool(c)
                rows=_invites(c)
                if not rows and INVITE_CODE and not c.execute("SELECT 1 FROM pocket_retired").fetchone():
                    salt=secrets.token_bytes(16)
                    c.execute("INSERT INTO pocket_invite(salt,digest,created) VALUES(?,?,?)",
                              (salt,_hash_invite(INVITE_CODE.encode(),salt),CLOCK()))
                    rows=_invites(c)
            generation=_match_invite(rows,raw[pos+1:end])
            if not generation:
                with self.tx() as c:
                    for k,cap,span in limits:self.budget(c,k,cap,span,False)
                    self._invite_pool(c,reserve=False)
                raise Problem("Invalid invite code",403)
            with self.tx() as c:
                for k,_,_ in limits:c.execute("UPDATE budget SET n=max(0,n-1) WHERE k=?",(k,))
                self._invite_pool(c,refund=cycle)
        token=secrets.token_hex(32)
        with self.tx() as c:
            _ban_check(c,ip)
            if register and not c.execute("SELECT 1 FROM pocket_invite WHERE generation=?",(generation,)).fetchone():
                raise Problem("Invalid invite code",403)
            account=c.execute("SELECT id,name,disabled FROM member WHERE pub=?",(pub,)).fetchone()
            if not account and register and name:
                try:
                    uid=c.execute("INSERT INTO member(name,pub) VALUES(?,?)",(name,pub)).lastrowid
                except sqlite3.IntegrityError:
                    raise Problem("Username is taken",409) from None
            elif not account:
                raise Problem("Identity unavailable",403)
            elif account[2]:
                raise Problem("Account suspended",403)
            else:
                uid,name,_=account
                if not _valid_grant(c,uid):
                    if not register:raise Problem("Invite required",403)
                    if generation!=c.execute("SELECT max(generation) FROM pocket_invite").fetchone()[0]:
                        raise Problem("Use the current invite",403)
            if register:
                c.execute("INSERT OR REPLACE INTO pocket_grant VALUES(?,?)",(uid,generation))
            _touch(c,uid,ip,"signin")
            c.execute("INSERT OR REPLACE INTO ticket VALUES(?,?,?)",(hashlib.sha256(token.encode()).digest(),uid,CLOCK()+1800))
        return packet(PROFILE,REGISTER,uid,name=name,data=token)

    @staticmethod
    def account(c,uid):
        row=c.execute("SELECT name,pub FROM member WHERE id=? AND disabled=0",(uid,)).fetchone()
        if row is None:raise Problem("Contact unavailable",409)
        return row

    @staticmethod
    def post(c,uid,data,mid=0):
        c.execute("INSERT INTO event(uid,mid,packet) VALUES(?,?,?)",(uid,mid,data))
        # Keep undelivered key exchanges until an ACK or the conversation
        # retention limit removes the row. Losing the event alone could
        # strand an old inbox key indefinitely. Other events stay bounded.
        c.execute("""DELETE FROM event WHERE uid=? AND id<=(
            SELECT id FROM event WHERE uid=? ORDER BY id DESC LIMIT 1 OFFSET 1024)
            AND NOT EXISTS(SELECT 1 FROM envelopes e WHERE e.mid=event.mid AND length(e.recipient)=69)""",(uid,uid))

    def upcoming(self,uid):
        with self.tx() as c:
            return c.execute("SELECT id,packet FROM event WHERE uid=? ORDER BY id LIMIT 1",(uid,)).fetchone()

    def ready_users(self):
        with self.tx() as c:
            return {row[0] for row in c.execute("SELECT DISTINCT uid FROM event")}

    def hello(self,uid):
        with self.tx() as c:
            row=c.execute("SELECT generation,sealed,created,used FROM inbox_key WHERE uid=?",(uid,)).fetchone()
            if not row:return packet(READY,peer=uid,aux=67,local=1)
            generation,sealed,at,used=row
            rotate=(used>=32 or (used>0 and CLOCK()-at>=86400)) and not self.pending_keys(c,uid)
            return packet(READY,peer=uid,aux=67,i=generation,local=int(rotate),data=sealed)

    @staticmethod
    def pending_keys(c,uid):
        waiting=c.execute("SELECT 1 FROM msg m JOIN envelopes e ON m.id=e.mid WHERE m.b=? AND length(e.recipient)=69 LIMIT 1",(uid,)).fetchone()
        # Let a recording finish under the point that was advertised when
        # its upload began. Abandoned transfers cannot delay future rotation.
        return waiting or c.execute("SELECT 1 FROM chunk WHERE b=? AND committed=0 AND at>=? LIMIT 1",(uid,CLOCK()-120)).fetchone()

    def publish(self,uid,previous,data):
        # Compare-and-swap within the same transaction as message acceptance.
        # Never orphan an outstanding packet even if it arrived during rekey.
        if previous>=0xffffffff or not 60+65+8<=len(data)<=60+65+72:raise Problem()
        sealed,signed=data[:60],data[60:]
        _pub(signed[:65])
        with self.tx() as c:
            _,pub=self.account(c,uid)
            row=c.execute("SELECT generation FROM inbox_key WHERE uid=?",(uid,)).fetchone()
            if (row[0] if row else 0)!=previous or (previous and self.pending_keys(c,uid)):
                return False
            body=b"PocketOS inbox 67"+U.pack(uid)+U.pack(previous+1)+signed[:65]
            try:_pub(pub[:65]).verify(signed[65:],body,ec.ECDSA(hashes.SHA256()))
            except InvalidSignature:raise Problem("Invalid key") from None
            c.execute("INSERT OR REPLACE INTO inbox_key VALUES(?,?,?,?,?,0)",(uid,previous+1,signed,sealed,CLOCK()))
        return True

    def approved(self,uid,peer):
        with self.tx() as c:
            r=self.related(c,uid,peer)
            return bool(r and r[1] and not self.blocked(c,uid,peer) and
                        c.execute("SELECT count(*) FROM inbox_key WHERE uid IN (?,?)",(uid,peer)).fetchone()[0]==2)

    def ack(self,uid,eid,wrapped=b""):
        with self.tx() as c:
            row=c.execute("SELECT mid FROM event WHERE id=? AND uid=?",(eid,uid)).fetchone()
            if not row:return
            if row[0]:
                envelope=c.execute("SELECT length(recipient) FROM envelopes WHERE mid=?",(row[0],)).fetchone()
                if envelope==(69,):
                    if len(wrapped)!=60:raise Problem("History key required")
                    c.execute("UPDATE envelopes SET recipient=? WHERE mid=?",(wrapped,row[0]))
                    c.execute("UPDATE inbox_key SET used=used+1 WHERE uid=?",(uid,))
            c.execute("DELETE FROM event WHERE uid=? AND id=?",(uid,eid))
            if row[0]:
                msg=c.execute("SELECT a,kind FROM msg WHERE id=? AND b=? AND receipt=0",(row[0],uid)).fetchone()
                if msg:
                    c.execute("UPDATE msg SET receipt=1 WHERE id=?",(row[0],))
                    self.post(c,msg[0],packet(DELIVERED,msg[1],uid,row[0]))

    @staticmethod
    def related(c,uid,peer):
        return c.execute("SELECT a,accepted FROM friend WHERE (a=? AND b=?) OR (a=? AND b=?)",(uid,peer,peer,uid)).fetchone()

    @staticmethod
    def blocked(c,uid,peer):
        return c.execute("""SELECT 1 FROM pocket_block
            WHERE (owner=? AND peer=?) OR (owner=? AND peer=?) LIMIT 1""",(uid,peer,peer,uid)).fetchone()

    @staticmethod
    def request_wait(c,sender,recipient):
        now=CLOCK()
        row=c.execute("""SELECT deadline,withdrawn FROM pocket_request_wait
            WHERE sender=? AND recipient=? AND deadline>?""",(sender,recipient,now)).fetchone()
        if row:return row[0]-now,row[1]

    @staticmethod
    def stop_request(c,sender,recipient,withdrawn):
        # Never re-arm a decline on retries. A withdrawal can race a decline
        # from an already displayed request. The recipient's decision wins.
        deadline=CLOCK()+(WITHDRAWN_WAIT if withdrawn else DECLINED_WAIT)
        c.execute("""INSERT OR REPLACE INTO pocket_request_wait VALUES(?,?,?,?)""",
                  (sender,recipient,deadline,int(withdrawn)))
        c.execute("DELETE FROM event WHERE uid=? AND substr(packet,1,6)=?",
                  (recipient,bytes((INCOMING,REQUEST))+U.pack(sender)))

    def block(self,c,uid,peer):
        # The same transaction also guards requests, uploads, ACKs and calls.
        # A simultaneous block from the other side remains independently valid.
        related=self.related(c,uid,peer)
        if not (related or self.blocked(c,uid,peer) or self.request_wait(c,peer,uid)):
            raise Problem("Contact unavailable",409)
        if not c.execute("INSERT OR IGNORE INTO pocket_block(owner,peer) VALUES(?,?)",(uid,peer)).rowcount:
            return
        pair=(uid,peer,peer,uid)
        c.execute("""DELETE FROM pocket_request_wait WHERE withdrawn=1 AND
            ((sender=? AND recipient=?) OR (sender=? AND recipient=?))""",pair)
        if not related:return
        c.execute("DELETE FROM friend WHERE (a=? AND b=?) OR (a=? AND b=?)",pair)
        c.execute("DELETE FROM chunk WHERE committed=0 AND ((a=? AND b=?) OR (a=? AND b=?))",pair)
        # Cancel outstanding deliveries. A negative receipt leaves the sender's
        # archive intact but cannot be read or restored by the recipient after
        # a later friendship. Retire any undelivered inbox key with its event.
        c.execute("""UPDATE msg SET receipt=-1 WHERE ((a=? AND b=?) OR (a=? AND b=?))
                     AND id IN (SELECT mid FROM event WHERE uid IN (?,?) AND mid!=0)""",(*pair,uid,peer))
        c.execute("""UPDATE envelopes SET recipient=x'' WHERE length(recipient)=69 AND mid IN
            (SELECT id FROM msg WHERE receipt=-1 AND ((a=? AND b=?) OR (a=? AND b=?)))""",pair)
        for own,other in ((uid,peer),(peer,uid)):
            c.execute("DELETE FROM event WHERE uid=? AND substr(packet,3,4)=?",(own,U.pack(other)))
        for (call,) in c.execute("""SELECT id FROM phone WHERE state!='closed'
                                    AND ((a=? AND b=?) OR (a=? AND b=?))""",pair).fetchall():
            c.execute("UPDATE phone SET state='closed',deadline=? WHERE id=?",(CLOCK(),call))
            self.post(c,uid,packet(ENDED,END,peer,call,data="Ended"))
            self.post(c,peer,packet(ENDED,END,uid,call,data="Ended"))
        # Old clients understand an ordinary removal. No block status or
        # username travels to the other device. The owner can resync after a
        # dropped reply without silently restoring the contact.
        self.post(c,uid,packet(REMOVED,REMOVE,peer))
        self.post(c,peer,packet(REMOVED,REMOVE,uid))

    @staticmethod
    def envelope(c,mid,own):
        r=c.execute("SELECT sender,recipient FROM envelopes WHERE mid=?",(mid,)).fetchone()
        if not r:return 0,b""  # history written by older firmware
        key=r[0] if own else r[1]
        return (2 if len(key)==60 else 4),key

    def _message(self,c,uid,peer,row):
        mid,a,local,kind,at,data=row
        name,pub=self.account(c,peer)
        flag,key=self.envelope(c,mid,uid==a)
        return packet(MESSAGE,kind,peer,mid,local,name,pub+key+data,int(uid==a)|flag,at)

    def data(self,uid,raw,ip):
        k,op,p,i,local,t,aux,name,data=unpack(raw)
        with self.tx() as c:
            myname,mypub=self.account(c,uid)
            _ban_check(c,ip)
            if not _valid_grant(c,uid):raise Problem("Invite required",403)
            if k==OK and op in OPERATIONS:_touch(c,uid,ip,OPERATIONS[op])
            def result(kind=OK,ident=i,payload=b"",who="",peer=p,extra=0):
                return packet(kind,op,peer,ident,local,who,payload,extra)
            if k==ACK:
                raise Problem()
            if op in (BLOCK,UNBLOCK,BLOCKS):
                if k!=OK or name or data or aux:raise Problem()
                if op==BLOCKS:
                    if p:raise Problem()
                else:
                    if not p or p==uid or i:raise Problem("Choose a contact")
                    if op==BLOCK:self.block(c,uid,p)
                    else:c.execute("DELETE FROM pocket_block WHERE owner=? AND peer=?",(uid,p))
                total=c.execute("SELECT count(*) FROM pocket_block WHERE owner=?",(uid,)).fetchone()[0]
                if op!=BLOCKS:return [result(extra=total)]
                # Six bounded names per response. Keep suspended contacts
                # visible to their blocker so unblocking never needs them online.
                offset=(min(i,max(0,total-1))//BLOCK_PAGE)*BLOCK_PAGE
                rows=c.execute("""SELECT b.peer,m.name FROM pocket_block b JOIN member m ON m.id=b.peer
                        WHERE b.owner=? ORDER BY b.id DESC LIMIT ? OFFSET ?""",(uid,BLOCK_PAGE,offset))
                return [result(ident=offset,payload=",".join(f"{peer}:{label}" for peer,label in rows),extra=total)]
            if k==OK and op==RENAME:
                if not name: raise Problem("Choose a username")
                try:
                    c.execute("UPDATE member SET name=? WHERE id=?",(name,uid))
                except sqlite3.IntegrityError:
                    raise Problem("Username is taken",409) from None
                for a,b in c.execute("SELECT a,b FROM friend WHERE (a=? OR b=?) AND accepted=1",(uid,uid)):
                    self.post(c,b if a==uid else a,packet(FRIEND,op,uid,name=name,data=mypub))
                return [result(PROFILE,payload=mypub,who=name,peer=uid)]
            if k==OK and op==SEARCH:
                row=c.execute("SELECT id,name,pub FROM member WHERE name=? AND id!=? AND disabled=0",(name,uid)).fetchone()
                if not row or self.blocked(c,uid,row[0]):return [result(FOUND,peer=0)]
                return [result(FOUND,payload=row[2],who=row[1],peer=row[0])]
            if p==uid or not p:raise Problem("Choose a contact")
            if self.blocked(c,uid,p):raise Problem("Contact unavailable",409)
            hisname,hispub=self.account(c,p)
            rel=self.related(c,uid,p)
            if k==OK and op==REQUEST:
                if rel:
                    return [result(FRIEND if rel[1] else (OUTGOING if rel[0]==uid else INCOMING),payload=hispub,who=hisname)]
                wait=self.request_wait(c,uid,p)
                if wait:
                    seconds=wait[0]
                    for span,unit in ((DAY,"day"),(3600,"hour"),(60,"minute"),(1,"second")):
                        if seconds>=span:break
                    count=(seconds+span-1)//span
                    raise Problem(f"Try again in {count} {unit}"+("s" if count!=1 else ""),429,seconds)
                for user in (uid,p):
                    if c.execute("SELECT count(*) FROM friend WHERE a=? OR b=?",(user,user)).fetchone()[0]>=100:
                        raise Problem("Contact list full")
                c.execute("INSERT INTO friend VALUES(?,?,0)",(uid,p))
                self.post(c,p,packet(INCOMING,op,uid,name=myname,data=mypub))
                return [result(OUTGOING,payload=hispub,who=hisname)]
            if k==OK and op in (ACCEPT,DENY,REMOVE):
                if not rel and op==DENY:
                    wait=self.request_wait(c,p,uid)
                    if wait:
                        if wait[1]:self.stop_request(c,p,uid,False)
                        return [result(REMOVED,payload=hispub,who=hisname)]
                if not rel or (op!=REMOVE and rel!=(p,0)):
                    raise Problem("Request unavailable",409)
                kind=FRIEND if op==ACCEPT else REMOVED
                if kind==FRIEND:
                    c.execute("UPDATE friend SET accepted=1 WHERE a=? AND b=?",(p,uid))
                    c.execute("""DELETE FROM pocket_request_wait WHERE withdrawn=1 AND
                        ((sender=? AND recipient=?) OR (sender=? AND recipient=?))""",(uid,p,p,uid))
                else:
                    if not rel[1]:
                        self.stop_request(c,rel[0],p if rel[0]==uid else uid,rel[0]==uid)
                    c.execute("DELETE FROM friend WHERE (a=? AND b=?) OR (b=? AND a=?)",(p,uid,p,uid))
                    c.execute("UPDATE phone SET state='closed',deadline=? WHERE (a=? AND b=?) OR (b=? AND a=?)",(CLOCK(),p,uid,p,uid))
                self.post(c,p,packet(kind,op,uid,name=myname,data=mypub))
                return [result(kind,payload=hispub,who=hisname)]
            if not rel or not rel[1]:raise Problem("Friend approval needed",403)
            if k==KEY:
                if op in (TEXT,VOICE,MAIL) and aux==67:
                    r=c.execute("SELECT generation,signed FROM inbox_key WHERE uid=?",(p,)).fetchone()
                    if not r:raise Problem("Contact needs to update",409,45)
                    return [result(KEY,payload=hispub+r[1],who=hisname,extra=r[0])]
                return [result(KEY,payload=hispub,who=hisname)]
            if k==UPLOAD and op in (VOICE,MAIL):
                if not local or i>=750 or not 28+324<=len(data)<=28+CHUNK or (len(data)-28)%324:
                    raise Problem()
                if c.execute("SELECT id FROM msg WHERE a=? AND local=?",(uid,local)).fetchone():
                    return [result(UPLOAD)]
                if not i:
                    c.execute("DELETE FROM chunk WHERE a=? AND local=? AND committed=0",(uid,local))
                if c.execute("SELECT count(*) FROM chunk WHERE a=? AND committed=0",(uid,)).fetchone()[0]>=1500:
                    raise Problem("Pending recordings full")
                if i:
                    prior=c.execute("SELECT length(data) FROM chunk WHERE a=? AND b=? AND kind=? AND local=? AND off=? AND committed=0",(uid,p,op,local,i-1)).fetchone()
                    if prior!=(CHUNK+28,):raise Problem("Upload interrupted")
                c.execute("INSERT OR REPLACE INTO chunk VALUES(?,?,?,?,?,?,?,0)",(uid,p,local,op,i,CLOCK(),data))
                return [result(UPLOAD)]
            if k!=OK:raise Problem()
            if op in (TEXT,VOICE,MAIL):
                if not local:raise Problem()
                prior=c.execute("SELECT id,b,kind FROM msg WHERE a=? AND local=?",(uid,local)).fetchone()
                if prior:
                    if prior[1:]!=(p,op):raise Problem("Duplicate ID",409)
                    return [result(ident=prior[0])]
                recipient=sender=None
                if aux:
                    if not 125+28<len(data)<=125+508:raise Problem()
                    current=c.execute("SELECT generation FROM inbox_key WHERE uid=?",(p,)).fetchone()
                    if current!=(aux,):raise Problem("Retrying delivery",409,1)
                    _pub(data[:65])
                    recipient,sender,data=U.pack(aux)+data[:65],data[65:125],data[125:]
                elif c.execute("SELECT 1 FROM inbox_key WHERE uid IN (?,?)",(p,uid)).fetchone():
                    raise Problem("Please update both devices",409,60)
                if not 28<len(data)<=508:raise Problem()
                if op!=TEXT:
                    if not c.execute("UPDATE chunk SET committed=1 WHERE a=? AND b=? AND local=? AND kind=?",(uid,p,local,op)).rowcount:
                        raise Problem("Upload incomplete")
                at=CLOCK()
                mid=c.execute("INSERT INTO msg(a,b,local,kind,at,data) VALUES(?,?,?,?,?,?)",(uid,p,local,op,at,data)).lastrowid
                if sender:c.execute("INSERT INTO envelopes VALUES(?,?,?)",(mid,sender,recipient))
                self.post(c,p,self._message(c,p,uid,(mid,uid,local,op,at,data)),mid)
                for old,a,oldlocal in c.execute("SELECT id,a,local FROM msg WHERE (a=? AND b=?) OR (a=? AND b=?) ORDER BY id DESC LIMIT -1 OFFSET 100",(uid,p,p,uid)).fetchall():
                    c.execute("DELETE FROM envelopes WHERE mid=?",(old,))
                    c.execute("DELETE FROM msg WHERE id=?",(old,))
                    c.execute("DELETE FROM chunk WHERE a=? AND local=?",(a,oldlocal))
                    c.execute("DELETE FROM event WHERE mid=?",(old,))
                LOG.info("%s",{TEXT:"message sent",VOICE:"voice message sent",MAIL:"voicemail sent"}[op])
                return [result(ident=mid,who=hisname)]
            if op==HISTORY:
                rows=c.execute("SELECT id,a,local,kind,at,data FROM msg WHERE ((a=? AND b=?) OR (a=? AND b=? AND receipt>=0)) AND id<? ORDER BY id DESC LIMIT 4",(uid,p,p,uid,i or 4294967296)).fetchall()
                return [self._message(c,uid,p,r) for r in reversed(rows)]+[result(ident=rows[-1][0] if rows else 0)]
            if op==READ:
                sel="id=? AND kind=9" if local==1 else "id<=? AND kind!=9"
                r=c.execute("SELECT max(id) FROM msg WHERE a=? AND b=? AND receipt BETWEEN 0 AND 1 AND "+sel,(p,uid,i)).fetchone()[0]
                if r:
                    c.execute("UPDATE msg SET receipt=2 WHERE a=? AND b=? AND receipt>=0 AND "+sel,(p,uid,i))
                    self.post(c,p,packet(SEEN,op,uid,r,local))
                return [result()]
            if op==DOWNLOAD and aux<750:
                r=c.execute("SELECT m.a,m.kind,m.local,x.data FROM msg m JOIN chunk x ON m.a=x.a AND m.local=x.local WHERE m.id=? AND ((m.a=? AND m.b=?) OR (m.a=? AND m.b=? AND m.receipt>=0)) AND x.off=? AND x.committed=1",(i,uid,p,p,uid,aux)).fetchone()
                if not r:raise Problem("Recording unavailable",409)
                total=c.execute("SELECT max(off)+1 FROM chunk WHERE a=? AND local=?",(r[0],r[2])).fetchone()[0]
                flag,key=self.envelope(c,i,uid==r[0]) if not aux else (0,b"")
                return [packet(DOWNLOADED,r[1],p,i,r[2],data=key+r[3],aux=aux|(flag<<27)|(total<<16)|(0 if total>aux+1 else 0x80000000)|(0x40000000 if uid==r[0] else 0))]
            if op in (CALL,RING,ANSWER,END):
                if op==CALL:
                    count=c.execute("SELECT count(*) FROM inbox_key WHERE uid IN (?,?)",(p,uid)).fetchone()[0]
                    if count and (count!=2 or aux!=67):raise Problem("Please update both devices",409)
                return self.call(c,uid,p,i,op,ip,myname,hisname)
            raise Problem()

    def close(self,c,i,a,b,old,reason,ip):
        if not c.execute("UPDATE phone SET state='closed',deadline=? WHERE id=? AND state!='closed'",(CLOCK(),i)).rowcount:
            return
        an=c.execute("SELECT name FROM member WHERE id=?",(a,)).fetchone()[0]
        bn=c.execute("SELECT name FROM member WHERE id=?",(b,)).fetchone()[0]
        self.post(c,a,packet(ENDED,END,b,i,name=bn,data=reason))
        self.post(c,b,packet(ENDED,END,a,i,name=an,data=reason))
        if old in ("offer","ring") and reason!="Declined":
            self.post(c,b,packet(MISSED,END,a,i,name=an))
        LOG.info("call ended")

    def call(self,c,user,peer,i,op,ip,own,other):
        now=CLOCK()
        pair=c.execute("SELECT id,a,b,state,deadline FROM phone WHERE state!='closed' AND (a IN (?,?) OR b IN (?,?))",(user,peer,user,peer)).fetchall()
        if op==CALL:
            if pair:
                if len(pair)==1 and pair[0][1:3]==(user,peer):
                    return [packet(CALLING,op,peer,pair[0][0],name=other)]
                raise Problem("Busy",409)
            i=c.execute("INSERT INTO phone(a,b,state,deadline) VALUES(?,?,'offer',?)",(user,peer,now+120)).lastrowid
            LOG.info("call started")
            return [packet(OK,op,peer,i,name=other)]
        record=next((x for x in pair if (x[0]==i or (op==END and not i and x[1]==user)) and set(x[1:3])=={user,peer}),None)
        if not record:raise Problem("Call ended",409)
        i,a,b,state,deadline=record
        if deadline<=now:raise Problem("Call ended",409)
        if op==END:
            self.close(c,i,a,b,state,("Declined" if user==b else "cancelled") if state!="active" else "Ended",ip)
        elif op==RING and state=="offer" and user==b:
            c.execute("UPDATE phone SET state='ring',deadline=? WHERE id=?",(now+60,i))
        elif op==ANSWER and user==b and state=="ring":
            c.execute("UPDATE phone SET state='active',deadline=? WHERE id=?",(now+12,i))
        else:raise Problem("Call state changed",409)
        return [packet(OK,op,peer,i)]

    def calls(self,online):
        now=CLOCK()
        out={}
        with self.tx() as c:
            for i,a,b,state,deadline,an,bn,ap,bp in c.execute("SELECT p.id,a,b,state,deadline,x.name,y.name,x.pub,y.pub FROM phone p JOIN member x ON p.a=x.id JOIN member y ON p.b=y.id WHERE state!='closed'").fetchall():
                if deadline<=now:
                    self.close(c,i,a,b,state,"Ended" if state=="active" else "No answer",online.get(a,online.get(b,"-")))
                    continue
                if state=="active" and a in online and b in online and deadline<=now+6:
                    c.execute("UPDATE phone SET deadline=? WHERE id=?",(now+12,i))
                for own,other,who in ((a,b,bn),(b,a,an)):
                    out[own]=(i,other,state,who,own==b,bp if own==a else ap)
        return out

def limit_command(store,user,raw):
    k,op,*_=unpack(raw)
    if k==OK:
        per={SEARCH:30,REQUEST:30,CALL:12,TEXT:120,VOICE:20,MAIL:20,RENAME:10,
             BLOCK:30,UNBLOCK:30,BLOCKS:120}.get(op)
        if per:
            store.limit("u%d.%d"%(user,op),per,86400 if op==REQUEST else 600 if op in (VOICE,MAIL) else 60,user)

class Relay:
    # A single asyncio loop multiplexes every live device. Only DB operations
    # run in the shared executor. Audio never touches SQLite or Redis.
    def __init__(self,store):
        self.store=store
        self.peers={}
        self.calls={}
        self.wake=asyncio.Event()
        self.lock=asyncio.Lock()
        self.policy_at=self.presence_at=0
    async def refresh(self):
        async with self.lock:await self._refresh()
    async def block(self,user,peer,raw,ip):
        # A concurrent refresh must never reinstall a pre-block call snapshot
        # after the owner's confirmation. Audio routing itself stays DB-free.
        async with self.lock:
            result=await asyncio.to_thread(self.store.data,user,raw,ip)
            for uid,other in ((user,peer),(peer,user)):
                call=self.calls.get(uid)
                if call and call[1]==other:del self.calls[uid]
                online=self.peers.get(uid)
                if online:online.withdraw(other)
            return result
    async def _refresh(self):
        now=time.monotonic()
        if self.peers and now>=self.policy_at:
            snapshot=self.peers.copy()
            denied=await asyncio.to_thread(self.store.live_policy,{u:p.ip for u,p in snapshot.items()},now>=self.presence_at)
            if now>=self.presence_at:self.presence_at=now+30
            self.policy_at=now+.8
            for u in denied:
                p=snapshot[u]
                if self.peers.get(u) is p:
                    del self.peers[u]
                    asyncio.create_task(p.ws.close(1008))
        self.calls=await asyncio.to_thread(self.store.calls,{u:p.ip for u,p in self.peers.items()})
        for p in tuple(self.peers.values()):
            if not p.initialized:continue
            r=self.calls.get(p.user)
            if not r or not p.last or p.last[0]!=r[0]:p.hello=None
            if r!=p.last:
                p.last=r
                if r:
                    i,peer,state,name,receiving,pub=r
                    kind=ACTIVE if state=="active" else (OFFER if receiving else CALLING) if state=="offer" else (OFFER if receiving else RINGING)
                    # The callee already showed the UI before confirming ring.
                    if not (receiving and state=="ring" and p.rang==i):
                        if receiving:p.rang=i
                        p.queue(packet(kind,CALL,peer,i,name=name,data=pub))
    async def ticker(self):
        while True:
            try:
                if self.peers or self.calls: await self.refresh()
                if self.peers:
                    # One index scan for the whole population rather than a
                    # transaction for every idle socket on every wake.
                    pending=await asyncio.to_thread(self.store.ready_users)
                    for u in pending:
                        p=self.peers.get(u)
                        if p:await p.deliver()
                await asyncio.wait_for(self.wake.wait(),timeout=1)
            except asyncio.TimeoutError:pass
            except (sqlite3.Error,OSError):await asyncio.sleep(1)
            self.wake.clear()
    async def client(self,ws):
        from websockets.exceptions import ConnectionClosed
        try:
            ip=clientIP(ws.request.headers.get("X-Real-IP",""))
            if not getattr(ws,"pocket_checked",False):
                await asyncio.to_thread(self.store.gate,ip,"live")
            if ws.request.path!="/cardputer/live" or "Origin" in ws.request.headers:raise Problem()
            token=ws.request.headers.get("Authorization","")
            if not token.startswith("Bearer "):raise Problem()
            user=await asyncio.to_thread(self.store.auth,token[7:],ip)
        except (Problem,KeyError):
            await ws.close(1008);return
        except (sqlite3.Error,OSError):
            await ws.close(1011);return
        old=self.peers.get(user)
        peer=Peer(user,ip,ws,self)
        self.peers[user]=peer
        if old:await old.ws.close(1008)
        pump=asyncio.create_task(peer.pump())
        try:
            peer.queue(await asyncio.to_thread(self.store.hello,user))
            peer.initialized=True
            await self.refresh()
            await peer.deliver()
            async for raw in ws:
                if self.peers.get(user)!=peer:break
                if type(raw)!=bytes:
                    await ws.close(1003);break
                try:await peer.process(raw)
                except Problem as e:peer.queue(error(e,raw))
        except ConnectionClosed:pass
        except (OSError,sqlite3.Error):await ws.close(1011)
        finally:
            if self.peers.get(user)==peer:self.peers.pop(user)
            pump.cancel()
            await asyncio.gather(pump,return_exceptions=True)

class Peer:
    def __init__(self,user,ip,ws,relay):
        self.user,self.ip,self.ws,self.relay=user,ip,ws,relay
        self.initialized=False
        self.hello=None
        self.hint_after=self.publish_after=self.rotate_after=0
        self.pending=self.rang=0
        self.last=None
        self.controls=deque()
        self.audio=deque(maxlen=2)
        self.out=asyncio.Event()
        self.delivering=asyncio.Lock()
        self.epoch=time.monotonic()
        self.frequency=0
        self.warn=self.last_audio=self.jitter=0
        self.renew=self.epoch+600
        self.next_count=0
        self.revision=0
    def withdraw(self,other):
        self.revision+=1
        if self.last and self.last[1]==other:
            self.hello=self.last=None
        target=U.pack(other)
        self.audio=deque((entry for entry in self.audio if entry[1][2:6]!=target),maxlen=2)
        def keep(frame):
            if frame[0]==EVENT and frame[7:11]==target:
                # A queued event hasn't left the relay, so no ACK can arrive.
                # If it was already sent, keep the one-in-flight contract. Its
                # late ACK finds no DB row and releases the slot as usual.
                if self.pending==U.unpack_from(frame,1)[0]:self.pending=0
                return False
            return frame[0] not in (HELLO,HINT,OFFER,CALLING,RINGING,ACTIVE,QUALITY) or frame[2:6]!=target
        self.controls=deque(frame for frame in self.controls if keep(frame))
    def queue(self,data,audio=False):
        if audio:self.audio.append((time.monotonic(),data))
        elif len(self.controls)<20:self.controls.append(data)
        else:
            asyncio.create_task(self.ws.close(1008));return
        self.out.set()
    async def pump(self):
        try:
            while True:
                await self.out.wait()
                if self.controls:data=self.controls.popleft()
                elif self.audio:
                    t,data=self.audio.popleft()
                    if time.monotonic()-t>.075:continue
                else:
                    self.out.clear();continue
                await asyncio.wait_for(self.ws.send(data),timeout=3)
        except Exception:
            await self.ws.close(1011)
    async def deliver(self):
        async with self.delivering:
            while self.initialized and not self.pending:
                revision=self.revision
                r=await asyncio.to_thread(self.relay.store.upcoming,self.user)
                if revision!=self.revision:continue
                if r:
                    self.pending=r[0]
                    self.queue(bytes([EVENT])+U.pack(r[0])+r[1])
                return
    async def process(self,raw):
        now=time.monotonic()
        if now-self.epoch>=1:self.epoch=now;self.frequency=0
        self.frequency+=1
        # Encrypted transfers can send 750 small chunks per minute of voice.
        # Pace them separately from control packets and 50 Hz live audio.
        if self.frequency>160:
            if raw and (raw[0]==UPLOAD or raw[:2]==bytes([OK,DOWNLOAD])):
                await asyncio.sleep(max(0,1-(now-self.epoch)))
            else:
                await self.ws.close(1008);return
        # All ordinary wire packets are at least 23 bytes. A supported
        # device may reuse an idle encrypted link instead of a second TLS slot.
        if len(raw)==17 and raw[0]==1:
            if now<self.next_count:return
            self.next_count=now+240
            try:
                await asyncio.to_thread(self.relay.store.count_install,raw)
                self.queue(b"\x01")
            except (sqlite3.Error,Problem,OSError):pass
            return
        if now>self.renew:
            # A live authenticated stream is a lease. Recheck account state
            # in place, independent of expiration of the initial HTTP ticket.
            def validate():
                with self.relay.store.tx() as c:
                    self.relay.store.account(c,self.user)
            try:await asyncio.to_thread(validate)
            except Problem:
                await self.ws.close(1008);return
            self.renew=now+600
        k,op,p,i,l,_,_,_,data=unpack(raw)
        if op>=BLOCK and k!=OK:raise Problem()
        if k==HINT:
            # Drop instead of queueing typing for an offline or busy device.
            # A pulse only reports activity. It never carries draft text.
            if now<self.hint_after or op!=TYPING or i>1 or len(raw)!=WIRE.size:return
            self.hint_after=now+0.25
            dst=self.relay.peers.get(p)
            if dst and dst.initialized and len(dst.controls)<4:
                revision=dst.revision
                if await asyncio.to_thread(self.relay.store.approved,self.user,p) and dst.revision==revision:
                    dst.queue(packet(HINT,TYPING,self.user,i))
            return
        if k==PREKEY:
            if p!=self.user or now<self.publish_after:raise Problem()
            self.publish_after=now+2
            await asyncio.to_thread(self.relay.store.publish,self.user,i,data)
            self.queue(await asyncio.to_thread(self.relay.store.hello,self.user))
            return
        if k==HELLO:
            call=self.relay.calls.get(self.user)
            if not call or call[:2]!=(i,p) or len(data)!=97 or op!=CALL:return
            if self.hello and self.hello[0]==i:return
            self.hello=(i,packet(HELLO,CALL,self.user,i,data=data))
            dst=self.relay.peers.get(p)
            # Announce both points exactly once, after both callers are
            # online. Reconnection creates a fresh Peer and hello.
            if dst and dst.initialized and dst.last and dst.last[0]==i and dst.hello and dst.hello[0]==i:
                dst.queue(self.hello[1])
                self.queue(dst.hello[1])
            return
        if k==AUDIO:
            call=self.relay.calls.get(self.user)
            if not call or call[:3]!=(i,p,"active") or len(data)!=352:return
            dst=self.relay.peers.get(p)
            if dst:
                dst.queue(packet(AUDIO,CALL,self.user,i,l,data=data),audio=True)
                if self.last_audio>0:
                    self.jitter=.92*self.jitter+.08*abs(now-self.last_audio-.020)
                self.last_audio=now
                if (self.jitter>.024 or self.ws.latency>.6) and now-self.warn>10:
                    self.warn=now
                    self.queue(packet(QUALITY,CALL,p,i,data="Your connection is unstable"))
                    dst.queue(packet(QUALITY,CALL,self.user,i,data=dst.last[3]+" connection unstable" if dst.last else "Connection unstable"))
            return
        if k==ACK:
            if i==self.pending and i:
                await asyncio.to_thread(self.relay.store.ack,self.user,i,data)
                self.pending=0
                self.relay.wake.set()
                await self.deliver()
            return
        if k==SYNC:
            await self.deliver()
            self.queue(packet(DRAIN,i=self.pending))
            return
        if k==PULSE:
            self.queue(packet(PULSE))
            if now>=self.rotate_after and not self.last and not self.pending:
                self.rotate_after=now+120
                status=await asyncio.to_thread(self.relay.store.hello,self.user)
                if unpack(status)[4]:self.queue(status)
            return
        await asyncio.to_thread(limit_command,self.relay.store,self.user,raw)
        if op==BLOCK:
            result=await self.relay.block(self.user,p,raw,self.ip)
        else:
            revision=self.revision
            result=await asyncio.to_thread(self.relay.store.data,self.user,raw,self.ip)
            if revision!=self.revision and op in (REQUEST,ACCEPT,SEARCH):
                # A previous lookup may have completed in a worker just before
                # the block. Never resurrect a profile after its removal push.
                other=unpack(result[0])[2]
                def withdrawn():
                    with self.relay.store.tx() as c:return self.relay.store.blocked(c,self.user,other)
                if other and await asyncio.to_thread(withdrawn):
                    if op==SEARCH:result=[packet(FOUND,SEARCH,local=l)]
                    else:raise Problem("Contact unavailable",409)
        for response in result:self.queue(response)
        if op in (CALL,RING,ANSWER,END,REMOVE) and k==OK:await self.relay.refresh()
        if k==OK and op!=DOWNLOAD:self.relay.wake.set()

def capabilities(ws,request,response):
    if response.status_code==101:
        response.headers["X-Pocket-Count"]="1"
        response.headers["X-Pocket-Blocks"]="1"
    return response

async def _run(store,bound):
    from websockets.asyncio.server import serve
    asyncio.get_running_loop().set_default_executor(
        ThreadPoolExecutor(max_workers=4,thread_name_prefix="pocket-db"))
    relay=Relay(store)
    async def admission(ws,request):
        try:
            ip=clientIP(request.headers.get("X-Real-IP",""))
            await asyncio.to_thread(store.gate,ip,"live")
            if ip=="unknown" or request.path!="/cardputer/live" or "Origin" in request.headers:raise Problem("Forbidden",403)
            ws.pocket_checked=True
        except Problem as e:
            r=ws.respond(e.status,"Connection refused")
            if e.retry:r.headers["Retry-After"]=str(e.retry)
            return r
        except (KeyError,OSError,sqlite3.Error):
            return ws.respond(503,"Unavailable")
    async with serve(relay.client,"127.0.0.1",PRIVATE_PORT,origins=[None],process_request=admission,process_response=capabilities,
                     compression=None,max_size=CAP,max_queue=8,write_limit=4096,
                     ping_interval=25,ping_timeout=12,close_timeout=2,
                     open_timeout=4,logger=_WIRE_LOG,server_header=None):
        bound.set()
        await relay.ticker()

_guard=threading.Lock()
_pid=None
def _ensure_relay(store):
    # Called on demand *after* Gunicorn fork. Every process which has served
    # a handshake can take over the single listener after a worker reload.
    global _pid
    with _guard:
        if _pid==os.getpid():return
        _pid=os.getpid()
        bound=threading.Event()
        def own():
            while True:
                try:
                    with (store.directory/"live.lock").open("a") as lock:
                        try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
                        except BlockingIOError:
                            bound.set()
                            fcntl.flock(lock,fcntl.LOCK_EX)
                        asyncio.run(_run(store,bound))
                except Exception:
                    LOG.error("Cardputer listener unavailable")
                    time.sleep(5)
        threading.Thread(name="cardputer-live",target=own,daemon=True).start()
        bound.wait(.5)

def _summary(c,body):
    kind=body.get("kind","")
    view=body.get("view","users")
    status=body.get("status","")
    sort=body.get("sort","recent")
    query=body.get("search","")
    days=body.get("days",7)
    page=body.get("page",0)
    if (view not in ("users","ips") or status not in ("","allowed","blocked","invite") or
        sort not in ("recent","active","name") or not isinstance(kind,str) or (kind and kind not in CATEGORIES) or
        not isinstance(query,str) or len(query)>96 or type(days)!=int or days not in (1,7,30) or
        type(page)!=int or not 0<=page<=1000000):
        raise Problem("Choose a valid filter")
    now=CLOCK()
    args={"first":now//DAY-days+1,"q":query.strip().lower(),"kind":kind}
    # Only aggregate counts, never message bodies or contact lists.
    stats="""WITH recent AS (
        SELECT uid,ip,n,at FROM pocket_activity
        WHERE day>=:first AND (:kind='' OR kind=:kind)
    ), counts AS (SELECT {column},sum(n) AS hits,max(at) AS last_event
        FROM recent GROUP BY {column}), entries AS ("""
    if view=="users":
        stats=stats.format(column="uid")+"""
        SELECT m.id AS id,m.name AS name,coalesce(p.ip,'') AS ip,
          m.disabled AS blocked,coalesce(t.hits,0) AS hits,
          coalesce(t.last_event,0) AS event_at,coalesce(p.seen,0) AS seen,
          EXISTS(SELECT 1 FROM pocket_ban WHERE ip=p.ip) AS ip_banned,
          (coalesce(g.generation,1)
           NOT IN (SELECT generation FROM pocket_valid)) AS needs_code,
          coalesce(g.generation,1) AS generation
        FROM member m LEFT JOIN pocket_grant g ON g.uid=m.id
        LEFT JOIN pocket_presence p ON p.uid=m.id LEFT JOIN counts t ON t.uid=m.id
        WHERE (:q='' OR instr(lower(m.name),:q)>0 OR instr(p.ip,:q)>0 OR EXISTS(
          SELECT 1 FROM recent x WHERE x.uid=m.id AND instr(x.ip,:q)>0)))"""
    else:
        stats=stats.format(column="ip")+"""
        SELECT x.ip AS ip,x.ip AS name,(b.ip IS NOT NULL) AS blocked,
          coalesce(t.hits,0) AS hits,coalesce(t.last_event,0) AS event_at,
          max(coalesce(b.at,0),coalesce(t.last_event,0),coalesce(p.seen,0)) AS seen,
          (SELECT count(DISTINCT uid) FROM recent r WHERE r.ip=x.ip) AS accounts,0 AS needs_code
        FROM (SELECT ip FROM recent UNION SELECT ip FROM pocket_presence
              UNION SELECT ip FROM pocket_ban) x
        LEFT JOIN pocket_ban b ON b.ip=x.ip
        LEFT JOIN (SELECT ip,max(seen) seen FROM pocket_presence GROUP BY ip) p ON p.ip=x.ip
        LEFT JOIN counts t ON t.ip=x.ip
        WHERE (:q='' OR instr(x.ip,:q)>0 OR EXISTS(SELECT 1 FROM recent r JOIN member m
          ON r.uid=m.id WHERE r.ip=x.ip AND instr(lower(m.name),:q)>0)))"""
    clause={"":"","allowed":" AND blocked=0","blocked":" AND blocked=1","invite":" AND needs_code=1 AND blocked=0"}[status]
    sortby={"recent":"event_at DESC,seen DESC" if kind else "seen DESC",
            "active":"hits DESC,event_at DESC,seen DESC","name":"name COLLATE NOCASE"}[sort]
    base=stats+" SELECT * FROM entries WHERE (:kind='' OR hits>0)"+clause
    total=c.execute("SELECT count(*) FROM ("+base+")",args).fetchone()[0]
    size=25
    page=min(page,max(0,(total-1)//size))
    args["offset"]=page*size
    cur=c.execute(base+" ORDER BY "+sortby+",name COLLATE NOCASE LIMIT 25 OFFSET :offset",args)
    rows=[dict(zip([d[0] for d in cur.description],r)) for r in cur]
    counts=dict(c.execute("""SELECT coalesce(g.generation,1),count(*) FROM member m
        LEFT JOIN pocket_grant g ON m.id=g.uid GROUP BY 1"""))
    def metadata(sql):
        return [dict(generation=g,created=t,label=l,users=counts.get(g,0))
                for g,t,l in c.execute(sql+" ORDER BY generation DESC")]
    invites=metadata("SELECT generation,created,label FROM pocket_invite")
    closed=metadata("SELECT generation,created,label FROM pocket_retired WHERE renew=0")
    return dict(rows=rows,count=total,page=page,size=size,invites=invites,closed=closed,stats=_stats(c,now),
                users=c.execute("SELECT count(*) FROM member").fetchone()[0],
                blocked=c.execute("SELECT count(*) FROM member WHERE disabled=1").fetchone()[0],
                bans=c.execute("SELECT count(*) FROM pocket_ban").fetchone()[0])

def _manage(c,body,ip,secret):
    action=body["action"]
    if action in ("rotate","retire","require"):
        rows=_invites(c)
        def stale():raise Problem("Invites changed. Refresh the dashboard.",409)
        if body.get("expected")!=[row[0] for row in rows]:stale()
        def close(g,renew):
            if type(g)!=int or not 1<=g<=0x7fffffff or type(renew)!=bool:raise Problem()
            if not c.execute("""INSERT INTO pocket_retired SELECT generation,label,created,?
                                FROM pocket_invite WHERE generation=?""",(renew,g)).rowcount:stale()
            c.execute("DELETE FROM pocket_invite WHERE generation=?",(g,))
        if action=="rotate":
            code=body.get("code")
            if not isinstance(code,str) or not re.fullmatch(r"[ -~]{1,128}",code) or not code.strip():
                raise Problem("Use 1–128 printable ASCII characters.")
            if code!=code.strip():raise Problem("Remove spaces at the beginning or end.")
            if type(body.get("keep"))!=bool:raise Problem()
            label=body.get("label","")
            if not isinstance(label,str) or len(label)>32 or not label.isprintable():
                raise Problem("Use a short, printable label.")
            if code==label.strip() or code.encode()==secret or secret in label.encode():
                raise Problem("Keep invite codes and passwords separate from labels.")
            if _match_invite(rows,code.encode()):raise Problem("That code is already active.")
            if len(rows)>=64 and body["keep"]:raise Problem("Retire one of the 64 active codes first.")
            salt=rows[0][1] if rows else secrets.token_bytes(16)
            digest=_hash_invite(code.encode(),salt)
            c.execute("INSERT INTO pocket_invite(salt,digest,created,label) VALUES(?,?,?,?)",
                      (salt,digest,CLOCK(),label.strip()))
            if rows and not body["keep"]:close(rows[0][0],body.get("renew",True))
        elif action=="retire":close(body.get("generation"),body.get("renew"))
        else:
            g=body.get("generation")
            if type(g)!=int or not 1<=g<=0x7fffffff:raise Problem()
            if not c.execute("UPDATE pocket_retired SET renew=1 WHERE generation=? AND renew=0",(g,)).rowcount:stale()
        _revoke(c)
    elif action in ("block","unblock"):
        address=body.get("ip")
        if not isinstance(address,str):raise Problem()
        address=clientIP(address.strip())
        if address=="unknown":raise Problem("Enter a single IPv4 or IPv6 address.")
        if action=="block":
            c.execute("INSERT OR IGNORE INTO pocket_ban VALUES(?,?)",(address,CLOCK()))
        else:c.execute("DELETE FROM pocket_ban WHERE ip=?",(address,))
    elif action in ("suspend","restore","delete"):
        uid=body.get("id")
        if type(uid)!=int or not 1<=uid<=0xffffffff:raise Problem()
        row=c.execute("SELECT name FROM member WHERE id=?",(uid,)).fetchone()
        if not row or row[0]!=body.get("name"):raise Problem("Account changed. Refresh the list.",409)
        if action=="delete":
            if body.get("confirm")!=row[0]:raise Problem("Type the exact username.")
            _delete_account(c,uid)
        else:
            c.execute("UPDATE member SET disabled=? WHERE id=?",(int(action=="suspend"),uid))
            if action=="suspend":c.execute("DELETE FROM ticket WHERE uid=?",(uid,))
    else:raise Problem("Unknown action")

def _console_headers(response,nonce=None):
    response.headers.update({
        "Cache-Control":"private, no-store, max-age=0","Pragma":"no-cache",
        "Referrer-Policy":"no-referrer","X-Frame-Options":"DENY",
        "X-Content-Type-Options":"nosniff","Cross-Origin-Resource-Policy":"same-origin",
        "Permissions-Policy":"camera=(), microphone=(), geolocation=()",
        "Content-Security-Policy":"default-src 'none'; base-uri 'none'; frame-ancestors 'none'; "
            "form-action 'none'; img-src data:; connect-src 'self'; "+
            (f"script-src 'nonce-{nonce}'; style-src 'nonce-{nonce}'" if nonce else "script-src 'none'"),
    })
    return response

def _console_error(e):
    from flask import jsonify
    r=jsonify(error=str(e),retry=e.retry)
    r.status_code=e.status
    if e.retry:r.headers["Retry-After"]=str(e.retry)
    return _console_headers(r)

def _console(store,ip):
    from flask import request,Response,jsonify
    try:
        local=request.remote_addr in (None,"","127.0.0.1","::1")
        if (ip=="unknown" or request.host.lower() not in (HOST,HOST+":443") or
            not (request.is_secure or (local and request.headers.get("X-Forwarded-Proto")=="https"))):
            raise Problem("HTTPS is required on the configured domain.",403)
        secret=_server_secret()
        form=request.cookies.get("pocket_form","")
        valid_form=re.fullmatch("[0-9a-f]{64}",form)
        if request.method in ("GET","HEAD"):
            nonce=secrets.token_urlsafe(24)
            if not valid_form:form=secrets.token_hex(32)
            html=ADMIN_PAGE.replace("@NONCE@",nonce).replace("@ENTRY@",_csrf(form))
            response=Response(html,mimetype="text/html")
            response.set_cookie("pocket_form",form,secure=True,httponly=True,samesite="Strict",path=ADMIN_PATH)
            return _console_headers(response,nonce)
        if (request.mimetype!="application/json" or request.headers.get("Origin")!="https://"+HOST or
            request.headers.get("X-Pocket-Console")!="1" or request.headers.get("Sec-Fetch-Site","same-origin")!="same-origin"):
            raise Problem("Use the admin page on this domain.",403)
        if not request.content_length or request.content_length>CAP:raise Problem("Request too large",413)
        body=request.get_json(silent=True)
        if not isinstance(body,dict) or not isinstance(body.get("action"),str):raise Problem()
        action=body["action"]
        token=request.cookies.get(COOKIE,"")
        db=store()
        with db.tx() as c:
            if action=="login":
                if not valid_form or not hmac.compare_digest(request.headers.get("X-Pocket-Entry","").encode(),_csrf(form).encode()):
                    raise Problem("Reload the sign-in page.",403)
                _credential(c,ip,body.get("username"),body.get("password"),secret)
                if re.fullmatch("[0-9a-f]{64}",token):
                    c.execute("DELETE FROM pocket_admin WHERE digest=?",(_admin_digest(secret,token),))
                token=secrets.token_hex(32)
                c.execute("INSERT INTO pocket_admin VALUES(?,?,?)",(_admin_digest(secret,token),CLOCK(),CLOCK()))
                c.execute("DELETE FROM pocket_admin WHERE rowid NOT IN (SELECT rowid FROM pocket_admin ORDER BY rowid DESC LIMIT 8)")
                response=jsonify(csrf=_csrf(token))
                response.set_cookie(COOKIE,token,secure=True,httponly=True,samesite="Strict",path=ADMIN_PATH)
            else:
                digest=_session(c,token,secret)
                if action=="list":
                    response=jsonify(csrf=_csrf(token),**_summary(c,body))
                else:
                    if not hmac.compare_digest(request.headers.get("X-Pocket-CSRF","").encode(),_csrf(token).encode()):
                        raise Problem("Reload the dashboard before trying again.",403)
                    if action=="logout":
                        c.execute("DELETE FROM pocket_admin WHERE digest=?",(digest,))
                        response=jsonify(ok=True)
                        response.delete_cookie(COOKIE,path=ADMIN_PATH,secure=True,httponly=True,samesite="Strict")
                    else:
                        _credential(c,ip,"admin",body.get("password"),secret)
                        _manage(c,body,ip,secret)
                        response=jsonify(ok=True)
        return _console_headers(response)
    except (UnicodeError,RecursionError):return _console_error(Problem("Invalid input."))
    except Problem as e:return _console_error(e)
    except (sqlite3.Error,OSError):return _console_error(Problem("Please try again shortly.",503,10))


# Inline assets are intentional. A self-hosted deployment needs one module.
ADMIN_PAGE=r"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="pocket-entry" content="@ENTRY@"><meta name="robots" content="noindex,nofollow"><title>PocketOS · Service admin</title>
<link rel="icon" href="data:,">
<style nonce="@NONCE@">
*{box-sizing:border-box} [hidden]{display:none!important}
:root{color-scheme:dark;--paper:#121b22;--edge:#293840;--low:#99adb6;--high:#64edcc;--red:#ff9d9f;--blue:#a1c4ff}
body{margin:0;background:#0a1016;color:#edf5f8;font:15px/1.53 system-ui,-apple-system,sans-serif;min-height:100vh}
body.locked{display:grid;place-items:center;background:radial-gradient(ellipse 50% 60% at 50% 40%,#103335,transparent),#0a1016}
main{width:min(1120px,94vw);margin:0 auto;padding-bottom:45px}
h1,h2,h3,p{margin:0}h1{font-size:clamp(25px,4vw,34px);letter-spacing:-.045em;line-height:1.2}h2{max-width:calc(100% - 55px);font-size:22px;letter-spacing:-.03em}h3{font-size:16px}
small,.muted,.sub{font-size:13px;color:var(--low)}.eyebrow{color:var(--high);font-weight:650;letter-spacing:.13em;font-size:11px;text-transform:uppercase}
button,input,select{font:inherit;color:inherit;border:1px solid var(--edge);border-radius:10px;background:#111b22;max-width:100%;min-width:0;padding:10px 13px;line-height:1.35}
button,select{cursor:pointer}button{font-size:14px;font-weight:600;transition:background .16s,transform .16s,border-color .16s}button:hover:not(:disabled){background:#22353f;border-color:#48636d}
button:active{transform:scale(.97)}button:disabled{opacity:.45;cursor:default}button.primary{background:var(--high);color:#07261f;border-color:transparent}button.primary:hover:not(:disabled){background:#9af9dc}
.danger{color:var(--red);border-color:#713940;background:#2c1c23}.danger:hover:not(:disabled){background:#50232c;border-color:#db7b82}button.bare{background:transparent;border-color:transparent;color:var(--low)}
:focus-visible{outline:2px solid var(--high);outline-offset:3px}input{width:100%;background:#0c141b;padding:12px 13px}input::placeholder{color:#8296a3}
label{font-size:14px;font-weight:550;display:block}label input{margin-top:6px;font-weight:400}label.check{display:flex;align-items:center;gap:9px;cursor:pointer}input[type=checkbox]{margin:0;width:17px;height:17px;accent-color:var(--high)}
.card,dialog{background:var(--paper);border:1px solid var(--edge);border-radius:20px}
#signin{width:min(410px,92vw);padding:clamp(23px,4vw,36px);box-shadow:0 28px 100px #0005}
#access{margin-top:28px}#access button{margin-top:2px;width:100%;padding:13px}#signin h1{margin:26px 0 6px}
.stack{display:grid;gap:16px;min-width:0}.stack>*{min-width:0}
.flex,.spread,.brand,nav,.filters,.actions{display:flex;align-items:center;gap:10px}.spread{justify-content:space-between;flex-wrap:wrap}.actions,.filters{flex-wrap:wrap}
.brand{font-size:18px;font-weight:700;letter-spacing:-.035em}.brand small{font-weight:450;letter-spacing:0;border-left:1px solid var(--edge);padding-left:12px;margin-left:2px}
#logo{width:42px;height:42px;display:block}header{padding:23px 0;border-bottom:1px solid var(--edge)}.intro{margin:34px 0 24px}.intro .muted{margin-top:8px;font-size:14px}
#numbers{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:12px;margin:0 0 26px}
#numbers>div{background:linear-gradient(125deg,#14242c,#111b22);border-radius:15px;border:1px solid var(--edge);padding:16px 19px;min-width:0}
#numbers span{display:block;font-size:14px;font-weight:600;color:#cce0e5}
#numbers strong{font-size:30px;line-height:1.12;display:block;margin:9px 0 4px;letter-spacing:-.04em;font-variant-numeric:tabular-nums;color:var(--high);overflow-wrap:anywhere}
#numbers>div:nth-child(n+3) strong{color:#acccff}
#numbers small{display:block}.trend{display:grid;grid-template-columns:1.2fr 1fr 1fr;gap:12px 6px;font-size:14px;text-align:right;font-variant-numeric:tabular-nums}.trend>:nth-child(3n+1){text-align:left}
nav{gap:5px;padding:4px;background:#0b1319;border:1px solid var(--edge);border-radius:13px}
nav button{background:transparent;border:0;color:var(--low)}nav button[aria-pressed=true]{background:#23413f;color:#a1f6e6;box-shadow:0 1px 6px #0001}
.filters{margin:16px 0;gap:9px}.filters input{flex:2 1 220px;font-size:14px}.filters select{font-size:14px;padding:12px 9px;flex:1 1 144px}
#table{overflow:hidden;border-radius:16px}table{width:100%;border-collapse:collapse;text-align:left;table-layout:fixed}
th{font-size:12px;color:var(--low);font-weight:550;background:#16212a}td,th{padding:15px 16px;overflow-wrap:anywhere}
th:first-child{width:24%}th:nth-child(2){width:24%}th:nth-child(3){width:17%}th:nth-child(4){width:18%}th:last-child{text-align:right}
td{border-top:1px solid #22313a;font-size:14px}td:last-child{text-align:right}tbody tr:hover{background:#192731}
.username{font-weight:640}.username span{display:block;font-weight:450;color:var(--low);font-size:12px;margin-top:3px}
.mono{font:13px ui-monospace,monospace;color:#c3d4de;overflow-wrap:anywhere}
.tag{display:inline-block;padding:3px 9px;color:var(--high);border-radius:8px;background:#16332f;font-size:12px;font-weight:550}
.ipNotice{display:block;color:var(--red);font-size:12px;margin-top:4px}.tag.blocked{background:#42262d;color:var(--red)}.tag.wait{background:#3b3120;color:#ffdb92}
#empty{padding:52px 18px;text-align:center;border-top:1px solid var(--edge)}footer{padding:14px 0}footer small{max-width:70%}
dialog{margin:auto;padding:24px;width:min(465px,94vw);max-height:90dvh;color:inherit;box-shadow:0 24px 90px #0009;overflow-wrap:anywhere}
dialog[open],#signin,main{animation:arrive .22s ease-out}dialog::backdrop{background:#030608c4;backdrop-filter:blur(4px)}
@keyframes arrive{from{opacity:0;transform:translateY(6px)}to{opacity:1;transform:none}}
#body{margin:16px 0 0}#verify label{font-weight:600}#body .code{display:grid;grid-template-columns:minmax(0,1fr) auto;align-items:center;gap:12px;padding:12px 0;border-top:1px solid var(--edge)}.code small{display:block;margin-top:4px}.code button{font-size:13px;padding:8px 10px}.code strong{font-size:15px}#body .stack{gap:0}#body .check input{flex:none}#body .spread{border-bottom:1px solid #243139;padding:9px 0;gap:4px}#body .sub{font-size:14px}
#close{font-size:23px;padding:0 8px}.error{font-size:14px;color:var(--red);overflow-wrap:anywhere}.error:empty{display:none}
#toast{pointer-events:none;position:fixed;bottom:22px;left:50%;transform:translateX(-50%);border:1px solid #36685f;background:#163531;color:#c0ffef;padding:12px 18px;border-radius:14px;box-shadow:0 8px 32px #0005;max-width:90vw}
#progress{height:2px;background:var(--high);width:100%;position:fixed;top:0;left:0;animation:fade .8s alternate infinite;z-index:5}
@keyframes fade{to{opacity:.15}}
@media(max-width:740px){
 #numbers{grid-template-columns:repeat(2,minmax(0,1fr));gap:9px;margin-bottom:18px}#numbers>div{padding:12px}#numbers span,#numbers small{font-size:12px}#numbers strong{font-size:25px}.actions{width:100%}
 header{padding:16px 0}.intro{margin:24px 0 18px}.brand small{display:none}
 .filters input{flex-basis:100%}.filters select{flex:1 1 42%;width:42%}
 thead{display:none}table,tbody{display:block}tbody tr{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:8px;border-top:1px solid var(--edge);padding:15px}tbody tr:first-child{border:0}
 td{padding:0;border:0}td:first-child{grid-column:1;grid-row:1}
 td:nth-child(2){grid-column:1/3;grid-row:2}td:nth-child(3){grid-column:2;grid-row:1;text-align:right}
 td:nth-child(4){grid-column:1;grid-row:3;color:var(--low);align-self:center;font-size:13px}td:nth-child(4)::after{content:" actions"}
 td:last-child{grid-column:2;grid-row:3}footer small{max-width:100%}nav{width:100%}nav button{flex:1}
 .filters input,select,input{font-size:16px}dialog{padding:18px}.actions button{flex:1 1 auto}
}
@media(prefers-reduced-motion:reduce){*{animation:none!important;transition:none!important}}
</style></head>
<body class="locked">
<div id="progress" hidden></div>
<div id="signin" class="card" hidden>
 <div id="brand" class="brand">
 <svg id="logo" viewBox="0 0 44 44" aria-hidden="true"><rect x="1" y="1" width="42" height="42" rx="13" fill="#64edcc"/><g fill="#092825"><rect x="8" y="10" width="28" height="24" rx="5"/></g><path fill="#64edcc" d="M12 14h20v10H12z"/><path d="M13 28h2m3 0h2m3 0h2m3 0h2" stroke="#64edcc" stroke-width="2" stroke-linecap="round"/><path d="m16 17 2 2-2 2m5 0h5" stroke="#092825" fill="none" stroke-width="1.6"/></svg>
 PocketOS <small>Service admin</small></div>
 <h1>Sign in</h1><p class="muted">Manage your Cardputer service.</p>
 <form id="access" class="stack" method="post">
  <label>Username<input id="username" autocomplete="username" required maxlength="64" spellcheck="false" autocapitalize="none"></label>
  <label>Password<input id="password" required type="password" autocomplete="current-password" maxlength="1024"></label>
  <p role="alert" class="error" id="loginError"></p>
  <button class="primary">Sign in</button>
 </form>
</div>
<main hidden>
<header class="spread"><div id="identity"></div><div class="flex"><button id="refresh">Refresh</button><button id="logout" class="bare">Sign out</button></div></header>
<div class="intro spread"><div><h1>Service activity</h1><p class="muted" id="totals"></p></div>
<div class="actions"><button id="stats">Usage</button><button id="invite" class="primary">Invites</button></div></div>
<section id="numbers" aria-label="Service totals">
 <div><span>Installs seen</span><strong id="installed">—</strong><small>All time</small></div>
 <div><span>Online installs</span><strong id="online">—</strong><small>Past hour</small></div>
 <div><span>Social accounts</span><strong id="members">—</strong><small>Joined by invite</small></div>
 <div><span>Active accounts</span><strong id="active">—</strong><small>Last 30 days</small></div>
</section>
<div class="spread"><nav><button id="users" aria-pressed="true">Accounts</button><button id="ips" aria-pressed="false">IP addresses</button></nav>
<button id="block" hidden>Ban an IP</button></div>
<div class="filters">
<input id="search" placeholder="Search username or IP" type="search" autocomplete="off" spellcheck="false" aria-label="Search username or IP" maxlength="96">
<select id="kind" aria-label="Activity type"><option value="">All activity</option><option value="messages">Messages</option><option value="voice">Voice &amp; voicemail</option><option value="calls">Calls</option><option value="search">Searches</option><option value="contacts">Contacts</option><option value="profile">Name changes</option><option value="signin">Sign-ins</option><option value="history">History</option><option value="reads">Read receipts</option></select>
<select id="days" aria-label="Activity period"><option value="1">Today</option><option value="7" selected>Last 7 days</option><option value="30">Last 30 days</option></select>
<select id="status" aria-label="Access"><option value="">All access</option><option value="allowed">Allowed</option><option value="blocked">Banned</option><option value="invite" id="pending">Invite required</option></select>
<select id="sort" aria-label="Sort"><option value="recent">Recently active</option><option value="active">Most active</option><option id="az" value="name">Username A–Z</option></select>
</div>
<p role="alert" class="error" id="error"></p>
<section id="table" class="card"><table><thead><tr><th id="nameTitle">Account</th><th id="ipTitle">Last IP</th><th>Access</th><th>Actions</th><th>Manage</th></tr></thead><tbody id="rows"></tbody></table>
<div id="empty" hidden><h3>No results</h3><p class="muted">Try another search or filter.</p></div></section>
<footer class="spread"><small id="range"></small><div class="flex"><button id="prev">Previous</button><button id="next">Next</button></div></footer>
</main>
<dialog id="modal" aria-labelledby="title"><div class="spread"><h2 id="title"></h2><button id="close" class="bare" aria-label="Close">×</button></div>
<form id="edit" method="post" class="stack"><div class="stack" id="body"></div><div id="verify" hidden></div><div class="error" id="dialogError" role="alert"></div><button class="primary" id="submit">Save</button></form></dialog>
<div role="status" id="toast" hidden></div>
<script nonce="@NONCE@">
'use strict';
const $=id=>document.getElementById(id),main=document.querySelector('main'),modal=$('modal');
let csrf='',view='users',page=0,invites=[],closedCodes=[],metrics=null,serial=0,timer,toastTimer,idle,locked=false;
function el(tag,text,cls){const e=document.createElement(tag);if(text!==undefined)e.textContent=text;if(cls)e.className=cls;return e}
function btn(text,fn,cls){const b=el('button',text,cls);b.type='button';b.onclick=fn;return b}
function notify(msg){clearTimeout(toastTimer);$('toast').textContent=msg;$('toast').hidden=false;toastTimer=setTimeout(()=>$('toast').hidden=true,4000)}
function resetIdle(){clearTimeout(idle);idle=setTimeout(()=>signin('Session expired. Sign in again.'),1800000)}
function signin(msg=''){
 ++serial;clearTimeout(timer);clearTimeout(idle);csrf='';if(modal.open)modal.close();invites=[];closedCodes=[];metrics=null;
 for(const key of ['installed','online','members','active','totals','range','error','toast'])$(key).textContent='';
 main.hidden=true;document.body.className='locked';$('rows').replaceChildren();$('body').replaceChildren();$('search').value='';
 $('signin').hidden=false;$('signin').prepend($('brand'));$('access').reset();$('username').focus();$('loginError').textContent=msg;
 $('progress').hidden=true;$('toast').hidden=true;
}
async function api(action,body={}){
 const res=await fetch('/cardputer/admin',{method:'POST',mode:'same-origin',cache:'no-store',redirect:'error',
 headers:{'Content-Type':'application/json','X-Pocket-Console':'1','X-Pocket-Entry':document.querySelector('meta[name=pocket-entry]').content,'X-Pocket-CSRF':csrf},body:JSON.stringify({action,...body})});
 const out=await res.json().catch(()=>({error:'Service unavailable. Retry shortly.'}));
 if(!res.ok||out.error){
  if(res.status===401){signin(csrf?'Session expired. Sign in again.':'');throw Error('')}
  throw Error((out.error||'Request failed.')+(out.retry?' Retry in '+Math.ceil(out.retry/60)+' min.':''));
 }
 if(out.csrf)csrf=out.csrf;
 resetIdle();return out
}
function format(t){return t?new Date(t*1000).toLocaleString(undefined,{dateStyle:'medium',timeStyle:'short'}):'No activity yet'}
function dialog(title,description,submit,handler,danger=false){
 $('title').textContent=title;$('dialogError').textContent='';$('body').replaceChildren();
 if(description)$('body').append(el('p',description,'sub'));
 const verify=$('verify');verify.replaceChildren();verify.hidden=!submit;
 const pw=submit?field(verify,'Admin password','password',1024):null;
 if(pw)pw.placeholder='Re-enter to confirm';
 const b=$('submit');b.hidden=!submit;b.textContent=submit||'';b.className=danger?'danger':'primary';
 $('edit').onsubmit=async e=>{
  e.preventDefault();if(locked||!handler)return;
  locked=true;b.disabled=true;$('close').disabled=true;$('dialogError').textContent='';
  try{const [action,data,done]=handler();const password=pw.value;pw.value='';await api(action,{...data,password});modal.close();notify(done);await load()}
  catch(err){$('dialogError').textContent=err.message}
  finally{locked=false;b.disabled=false;$('close').disabled=false}
 };
 if(!modal.open)modal.showModal();modal.scrollTop=0;
 return $('body')
}
$('close').onclick=()=>modal.close();modal.oncancel=e=>{if(locked)e.preventDefault()};
modal.onclose=()=>{if(!modal.open){$('body').replaceChildren();$('verify').replaceChildren();$('edit').onsubmit=null}};
function field(parent,name,type='text',max=128){
 const label=el('label',name),input=el('input');input.type=type;input.maxLength=max;input.required=true;
 input.autocomplete='off';input.spellcheck=false;input.autocapitalize='none';label.append(input);parent.append(label);return input
}
function line(box,label,value){const l=el('div',undefined,'spread');l.append(el('span',label,'muted'),el('strong',value));box.append(l)}
function totals(d){
 metrics=d.stats;
 const m=d.stats;
 for(const [key,n] of Object.entries({installed:m.installs,online:m.hour,members:d.users,active:m.active})){
  $(key).textContent=n.toLocaleString()
 }
}
$('stats').onclick=()=>{
 const m=metrics;if(!m)return;
 const box=dialog('Usage','An install counts once, even without a social account. A full erase can create a new install. Only devices that check in appear here.');
 line(box,'Installs online · 30 days',m.month.toLocaleString());
 line(box,'Accounts connected · 30 days',m.connected.toLocaleString());
 line(box,'Accounts active · 30 days',m.active.toLocaleString());
 box.append(el('p','Connected includes background sync. Active counts social actions such as messages, calls, searches and contact changes in the last 30 UTC days. Sign-ins and history refreshes alone do not count.','sub'));
 if(m.history.length){
  box.append(el('div','Installations by month · UTC','eyebrow'));
  const table=el('div',undefined,'trend');
  for(const text of ['Month','New','Online'])table.append(el('small',text));
  for(const h of m.history){
   const stamp=new Date(Date.UTC(Math.floor(h.month/100),h.month%100-1,1));
   table.append(el('span',stamp.toLocaleDateString(undefined,{month:'short',year:'numeric',timeZone:'UTC'})),el('strong','+'+h.added.toLocaleString()),el('strong',h.online.toLocaleString()))
  }
  box.append(table);
 }
};
function check(parent,text,value){
 const input=el('input'),label=el('label',undefined,'check');input.type='checkbox';input.checked=value;
 label.append(input,el('span',text));parent.append(label);return input
}
function invite(){
 const expected=invites.map(i=>i.generation),old=invites.length;
 const title=i=>'#'+i.generation+(i.label?' · '+i.label:'');
 function add(){
  const first=!old&&!closedCodes.length;
  const box=dialog(first?'Set invite code':'Add invite',first?'Enter your existing code here. Current accounts stay connected.':'The new code becomes current. You can retire other codes individually.',first?'Set invite code':'Add invite',()=>{
   if(code.value!==again.value)throw Error('Codes do not match.');
   if(code.value.trim()!==code.value||!/^[ -~]{1,128}$/.test(code.value))throw Error('Use 1–128 printable characters without spaces at the ends.');
   return ['rotate',{expected,label:label.value,code:code.value,keep:!old||keep.checked},'Invite code saved.']
  });
  const label=field(box,'Label (optional)','text',32);label.required=false;label.placeholder='December group';
  const code=field(box,'New invite code','password'),again=field(box,'Confirm code','password');
  code.autocomplete=again.autocomplete='new-password';
  box.append(el('small','1–128 printable ASCII characters. Codes cannot be read back. Use up to 64 for older devices.'));
  const keep=old&&check(box,'Keep '+title(invites[0])+' active',true);
  if(old){
   const note=el('p','','sub');box.append(note);
   keep.onchange=()=>{note.hidden=keep.checked;note.textContent='This will retire #'+expected[0]+' and require its users to enter the new code. Other codes stay active.'};
   keep.onchange()
  }
  label.focus()
 }
 function retire(i,closed){
  const generation=i.generation,only=!closed&&old===1;
  const replacement=invites.find(x=>closed||x.generation!==generation);
  const explanation=replacement?'Affected users will need the current code #'+replacement.generation+' to reconnect.':'Affected users cannot reconnect until you add another code.';
  const box=dialog(closed?'Require new code?':'Retire invite?',title(i)+(closed?' is closed to new sign-ups.':' will stop accepting new sign-ups.'),closed?'Require new code':'Retire code',()=>[
    closed?'require':'retire',{expected,generation,renew:closed||renew.checked},closed?'New code required.':'Invite retired.'
  ],true);
  if(only)box.append(el('p','This is the last active code.','sub'));
  const renew=!closed&&check(box,'Require existing users to enter a new code',false);
  const note=el('p','','sub');box.append(note);
  const update=()=>note.textContent=(closed||renew.checked?explanation:'Current users stay connected. You can require a new code later.')+' Their identities stay intact.';
  if(renew)renew.onchange=update;
  update()
 }
 if(!old&&!closedCodes.length)return add();
 const box=dialog('Invite codes','Only labels and account counts are shown. Keep a private copy of each code.');
 box.append(btn('Add invite',add,'primary'));
 function list(items,closed){
  if(!items.length)return;
  const group=el('div',undefined,'stack');box.append(group);
  group.append(el('div',closed?'Closed to new sign-ups':'Active codes','eyebrow'));
  for(const i of items){
   const row=el('div',undefined,'code'),info=el('div');
   info.append(el('strong',title(i)),el('small',(!closed&&i===invites[0]?'Current · ':'')+i.users+(i.users===1?' account':' accounts')),el('small',format(i.created)));
   row.append(info,btn(closed?'Require new code':'Retire',()=>retire(i,closed)));
   group.append(row)
  }
 }
 list(invites,false);list(closedCodes,true);
}
function address(ip='',blocked=false){
 const box=dialog(blocked?'Lift IP ban?':'Ban an IP address',blocked?'Devices at this address will be able to reconnect.':'This affects all devices sharing this address. The admin console remains accessible.',blocked?'Lift IP ban':'Ban IP',()=>[blocked?'unblock':'block',{ip:value.value.trim()},blocked?'IP ban removed.':'IP banned.'],!blocked);
 const value=field(box,'IPv4 or IPv6 address','text',45);value.value=ip;value.readOnly=!!ip;
}
function member(r){
 const box=dialog(r.name,'Account #'+r.id);
 line(box,'Invite',r.needs_code?'New code required':'#'+r.generation);
 line(box,'Last seen',format(r.seen));line(box,'Last IP',r.ip||'Unknown');line(box,'Selected activity',r.hits.toLocaleString());
 const identity={id:r.id,name:r.name};
 box.append(btn(r.blocked?'Lift account ban':'Ban account',()=>dialog(r.blocked?'Restore '+r.name+'?':'Ban '+r.name+'?',r.blocked?'This account will be able to reconnect.':'This account will be disconnected. Its data will be retained. Other users at the same IP are unaffected.',r.blocked?'Restore account':'Ban account',()=>[r.blocked?'restore':'suspend',identity,r.blocked?'Account restored.':'Account banned.'],!r.blocked)));
 if(r.ip&&r.ip!=='unknown')box.append(btn(r.ip_banned?'Lift IP ban':'Ban last IP',()=>address(r.ip,r.ip_banned)));
 box.append(btn('Delete account',()=>{
  const b=dialog('Delete '+r.name+'?','Permanently removes this account, relationships, messages in both directions, recording data and activity from the live service. Backups and device copies remain.','Permanently delete',()=>['delete',{...identity,confirm:confirm.value},'Account deleted.'],true);
  const confirm=field(b,'Type '+r.name+' to confirm','text',20);
 },'danger'))
}
function row(r){
 const users=view==='users',tr=el('tr'),name=el('td',users?r.name:r.ip,users?'username':'username mono');
 name.append(el('span',format($('kind').value?r.event_at:r.seen)));
 const access=el('td'),required=users&&r.needs_code;
 const tag=el('span',r.blocked?'Banned':required?'Needs code':'Allowed','tag'+(r.blocked?' blocked':required?' wait':''));
 access.append(tag);
 if(users&&r.ip_banned)access.append(el('small','Last IP banned','ipNotice'));
 const act=el('td'),manage=btn(users?'Manage':r.blocked?'Unban':'Ban IP',()=>users?member(r):address(r.ip,r.blocked));
 if(!users&&r.ip==='unknown')manage.disabled=true;
 act.append(manage);
 tr.append(name,el('td',users?(r.ip||'—'):r.accounts+' in period',users?'mono':''),access,el('td',r.hits.toLocaleString()),act);
 return tr
}
async function load(next=page){
 const seq=++serial;$('progress').hidden=false;$('error').textContent='';
 const body={view,search:$('search').value.trim(),kind:$('kind').value,sort:$('sort').value,status:$('status').value,days:+$('days').value,page:next};
 try{
  const d=await api('list',body);if(seq!==serial)return;
  document.body.className='';$('identity').append($('brand'));$('signin').hidden=true;main.hidden=false;
  invites=d.invites;closedCodes=d.closed;page=d.page;totals(d);
  $('invite').textContent=(invites.length||closedCodes.length)?'Invite codes':'Set invite code';
  const plural=(n,label)=>n+' '+label+(n===1?'':'s');
  $('totals').textContent=plural(d.blocked,'banned account')+'  ·  '+plural(d.bans,'banned IP');
  $('rows').replaceChildren(...d.rows.map(row));$('empty').hidden=d.rows.length>0;
  $('prev').disabled=!page;$('next').disabled=(page+1)*d.size>=d.count;
  $('range').textContent=(d.count?(page*d.size+1)+'–'+(page*d.size+d.rows.length)+' of '+d.count:'0 results')+'  ·  Actions counted by UTC day. Live audio and heartbeats excluded.';
 }catch(err){
  if(seq!==serial)return;
  if(main.hidden)signin(err.message);
  else{$('error').textContent=err.message;$('rows').replaceChildren();$('range').textContent='';$('empty').hidden=true}
 }finally{if(seq===serial)$('progress').hidden=true}
}
function switchView(next){
 view=next;
 $('users').setAttribute('aria-pressed',view==='users');$('ips').setAttribute('aria-pressed',view==='ips');
 $('nameTitle').textContent=view==='users'?'Account':'Address';$('ipTitle').textContent=view==='users'?'Last IP':'Accounts';
 $('az').textContent=view==='users'?'Username A–Z':'IP address';$('block').hidden=view==='users';
 $('pending').hidden=view==='ips';$('status').value='';$('search').value='';load(0)
}
$('access').onsubmit=async e=>{
 e.preventDefault();const b=$('access').querySelector('button');b.disabled=true;$('loginError').textContent='';
 try{await api('login',{username:$('username').value,password:$('password').value});await load(0)}
 catch(err){$('loginError').textContent=err.message}
 finally{$('password').value='';b.disabled=false}
};
$('logout').onclick=async()=>{try{await api('logout');signin()}catch(err){if(err.message)$('error').textContent=err.message}};
$('refresh').onclick=()=>load();$('invite').onclick=invite;$('block').onclick=()=>address();
$('users').onclick=()=>switchView('users');$('ips').onclick=()=>switchView('ips');
$('prev').onclick=()=>load(page-1);$('next').onclick=()=>load(page+1);
$('search').oninput=()=>{clearTimeout(timer);timer=setTimeout(()=>load(0),280)};
for(const id of ['kind','days','status','sort'])$(id).onchange=()=>load(0);
window.addEventListener('pageshow',e=>{if(e.persisted)location.reload()});
load(0);
</script></body></html>"""


def install(app,csrf,limiter,get_client_ip):
    """Register isolated device endpoints, leaving existing website hooks intact."""
    from flask import Blueprint,Response,request
    global LOG
    LOG=app.logger
    bp=Blueprint("cardputer",__name__,url_prefix="/cardputer")
    init=threading.Lock()
    db=None
    def store():
        nonlocal db
        if db is None:
            with init:
                if db is None:db=Store()
        return db
    def respond(data,code=200,retry=0):
        r=Response(data,code,mimetype="application/octet-stream")
        r.headers["Cache-Control"]="no-store"
        if retry:r.headers["Retry-After"]=str(retry)
        return r
    # Exact known paths share ceilings by traffic class. Unknown URLs are
    # charged to one bounded bucket, even on standalone installs.
    @app.before_request
    def pocket_gate():
        if not (request.path=="/cardputer" or request.path.startswith("/cardputer/")):return
        route=request.path[len("/cardputer/"):]
        ip=clientIP(get_client_ip())
        try:
            store().gate(ip,route)
        except (OSError,sqlite3.Error):
            return respond(b"",503,10)
        except Problem as e:
            if route=="admin":return _console_error(e)
            return respond(error(e),e.status,e.retry)
        if route not in DEVICE_ROUTES and route not in ("admin","count"):return respond(b"",403)
    @bp.route("/count",methods=["POST"],provide_automatic_options=False)
    def count():
        if (request.host.lower() not in (HOST,HOST+":443") or
            request.mimetype!="application/octet-stream" or request.query_string or
            request.headers.get("Cookie") or request.headers.get("Authorization") or
            request.headers.get("Origin") or request.content_length!=17):
            return respond(b"",400)
        try:
            store().count_install(request.get_data(cache=False))
            return respond(b"\x01")
        except Problem:return respond(b"",400)
        except (sqlite3.Error,OSError):return respond(b"",503,60)

    def dispatch():
        if (request.host.split(":")[0].lower()!=HOST or request.headers.get("Origin")
            or request.headers.get("Cookie") or request.mimetype!="application/octet-stream"):
            return respond(b"",403)
        if request.content_length is None and request.headers.get("Transfer-Encoding"):return respond(b"",413)
        if (request.content_length or 0)>CAP:return respond(b"",413)
        raw=request.get_data(cache=False) if request.content_length else b""; ip=clientIP(get_client_ip())
        try:
            q=request.path.rsplit("/",1)[-1]
            s=store()
            if q=="challenge":return respond(s.challenge(ip))
            if q in ("session","register"):
                result=s.signin(ip,raw,q=="register")
                _ensure_relay(s)
                return respond(result)
            token=request.headers.get("Authorization","")
            uid=s.auth(token[7:] if token.startswith("Bearer ") else "",ip)
            if q=="sync":
                _ensure_relay(s)
                if len(raw)==4:s.ack(uid,U.unpack(raw)[0])
                elif raw:raise Problem()
                s.calls({uid:ip})
                r=s.upcoming(uid)
                return respond(bytes([EVENT])+U.pack(r[0])+r[1] if r else packet(DRAIN))
            k,op,*_=unpack(raw)
            allowed={"profile":(RENAME,),"contacts":(REQUEST,ACCEPT,DENY,REMOVE,BLOCK,UNBLOCK,BLOCKS),
                     "messages":(TEXT,READ,HISTORY),"calls":(CALL,RING,ANSWER,END),
                     "media":(VOICE,MAIL,DOWNLOAD),"search":(SEARCH,)}
            if op not in allowed[q] or k not in (OK,UPLOAD,KEY):raise Problem()
            limit_command(s,uid,raw)
            responses=s.data(uid,raw,ip)
            return respond(b"".join(struct.pack("<H",len(z))+z for z in responses))
        except Problem as e:return respond(error(e,raw if q not in ("challenge","session","register") else b""),e.status,e.retry)
        except (sqlite3.Error,OSError):return respond(error(Problem("Service busy")),503,10)
    for route in DEVICE_ROUTES:
        bp.add_url_rule("/"+route,route,dispatch,methods=["POST"],provide_automatic_options=False)
    @bp.route("/admin",methods=["GET","POST"],provide_automatic_options=False)
    def pocket_admin():
        return _console(store,clientIP(get_client_ip()))
    csrf.exempt(bp)
    # The app's Flask-Limiter defaults and global abuse/capacity gates continue
    # to apply. More-specific quotas in the dedicated Store span all workers.
    app.register_blueprint(bp)


def create_app():
    """Optional standalone WSGI entry point behind the loopback Nginx proxy."""
    from flask import Flask, request
    from flask_wtf.csrf import CSRFProtect
    site = Flask("pocket_relay", static_folder=None)
    site.config["MAX_CONTENT_LENGTH"] = CAP

    @site.before_request
    def local_proxy():
        if (request.remote_addr not in ("127.0.0.1", "::1")
                or request.headers.get("X-Forwarded-Proto") != "https"
                or clientIP(request.headers.get("X-Real-IP")) == "unknown"):
            return "", 403

    install(site, CSRFProtect(site), None, lambda: request.headers["X-Real-IP"])
    return site
