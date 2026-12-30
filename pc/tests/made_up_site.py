"""Answers like autochart.dev for the tests of the native library. Writes its address into the file named by the argument."""

import hashlib
import io
import json
import subprocess
import sys
import tempfile
import time
import zipfile
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

projectRoot = Path(__file__).resolve().parent.parent.parent
token = "secret-token"
song = bytes(range(256)) * 1500
cover = b"\xff\xd8\xff\xe0 no real picture"


def levelArchive() -> bytes:
    content = io.BytesIO()
    with zipfile.ZipFile(content, "w") as archive:
        archive.writestr("Info.dat", "{}")
        archive.writestr("Hard.dat", "{}")
        archive.writestr("song.egg", song)
    return content.getvalue()


# The seed 00 01 .. 1f, whose public half builds for a site on this computer trust.
testKey = bytes.fromhex("302e020100300506032b657004220420") + bytes(range(32))


def pcPackage() -> bytes:
    manifest = {
        "$schema": "",
        "version": "99.0.0",
        "gameVersion": "1.47.0",
        "dependsOn": json.loads((projectRoot / "pc/plugin/manifest.json").read_text())["dependsOn"],
    }
    content = io.BytesIO()
    with zipfile.ZipFile(content, "w") as package:
        package.writestr("Plugins/AutoChart.dll", b"MZ" + json.dumps(manifest, indent=2).encode() + b"\0")
        package.writestr("Libs/Native/autochart-engine.dll", "native")
    return content.getvalue()


def signedUpdate(package: bytes) -> bytes:
    """What scripts/make_update.py makes for a release."""
    with tempfile.TemporaryDirectory() as folder:
        paths = {name: Path(folder) / name for name in ("key.der", "AutoChart-PC.zip", "update.txt")}
        paths["key.der"].write_bytes(testKey)
        paths["AutoChart-PC.zip"].write_bytes(package)
        script = [sys.executable, "-I", str(projectRoot / "scripts/make_update.py"), "--key", str(paths["key.der"])]
        options = ["--notes", "New stages", "--output", str(paths["update.txt"]), str(paths["AutoChart-PC.zip"])]
        subprocess.run(script + options, check=True, stdout=subprocess.DEVNULL)
        return paths["update.txt"].read_bytes()


updatePackage = pcPackage()
archive = levelArchive()
files = {
    "/api/files/level.zip": archive,
    "/api/files/cover.jpg": cover,
    "/api/v1/mod/update": signedUpdate(updatePackage),
    "/api/v1/mod/99.0.0/AutoChart-PC.zip": updatePackage,
}


def levelNamed(levelId: str, title: str, address: str, archiveHash: str) -> dict:
    return {
        "id": levelId,
        "version": 2,
        "title": title,
        "songName": title,
        "songAuthorName": "Björk",
        "songLicence": "CC BY 4.0",
        "mapper": "Mia",
        "aiGenerated": True,
        "durationSeconds": 95.5,
        "difficulties": [{"characteristic": "Standard", "name": "Hard", "notes": 300, "notesPerSecond": 3.1}],
        "upvotes": 4,
        "downvotes": 1,
        "downloads": 20,
        "coverUrl": f"{address}/api/files/cover.jpg",
        "archiveUrl": f"{address}/api/files/level.zip",
        "archiveSha256": archiveHash,
    }


def levelsFor(address: str, query: str) -> dict:
    archiveHash = hashlib.sha256(archive).hexdigest()
    levels = [
        levelNamed("ab1", "Jóga", address, archiveHash),
        levelNamed("ab2", "Damaged", address, "0" * 64),
    ]
    return {"levels": [level for level in levels if query in level["title"]], "hasMore": False}


def usableLevel(address: str) -> dict:
    return levelsFor(address, "Jóga")["levels"][0]


def friendPlay(address: str) -> dict:
    return {
        "characteristic": "Standard",
        "difficulty": "Hard",
        "accuracy": 0.95,
        "isBeingChecked": False,
        "beatsYou": True,
        "ownAccuracy": 0.9,
        "level": usableLevel(address),
    }


def opponent(playId: str, name: str) -> dict:
    return {"playId": playId, "playerName": name, "accuracy": 0.9}


def challenge(address: str) -> dict:
    return {
        "title": "Week 1",
        "phase": "voting",
        "songName": "Jóga",
        "songAuthorName": "Björk",
        "songLicence": "CC BY 4.0",
        "mappingEndsAt": "2026-01-01T00:00:00Z",
        "votingEndsAt": "2099-01-01T00:00:00Z",
        "entries": [{**usableLevel(address), "winner": False, "votes": None}],
    }


def sentDare(address: str) -> dict:
    return {
        **opponent("p1", "Ben"),
        "code": "d1",
        "score": 1000,
        "characteristic": "Standard",
        "difficulty": "Hard",
        "sentAt": "2026-12-29T10:00:00.000Z",
        "level": usableLevel(address),
    }


def accountAnswers(address: str) -> dict[str, dict]:
    level = usableLevel(address)
    playlist = {"id": "p1", "title": "Evening", "description": "", "owner": "Jo", "levels": [level]}
    suggestion = {"level": level, "characteristic": "Standard", "difficulty": "Hard", "stars": 4.5}
    ben = {"id": "ben1", "name": "Ben", "beatCount": 1, "plays": [friendPlay(address)]}
    return {
        "/api/v1/headset": {
            "accountName": "Mia",
            "songs": [
                {
                    "id": "s1",
                    "name": "Jóga",
                    "extension": ".mp3",
                    "bytes": len(song),
                    "sha256": hashlib.sha256(song).hexdigest(),
                }
            ],
        },
        "/api/v1/headset/levels": {"accountId": "a1", "levels": []},
        "/api/v1/headset/ranking": {"agreed": True, "excluded": False},
        "/api/v1/headset/playlists": {"playlists": [playlist]},
        "/api/v1/headset/suggestions": {"enabled": True, "stars": 4.2, "suggestions": [suggestion]},
        "/api/v1/headset/challenge": {"vote": None, "ownLevelId": "ab2"},
        "/api/v1/headset/friends": {"friends": [ben], "requests": [{"id": "carl1", "name": "Carl"}]},
        "/api/v1/headset/friends/ben1": {"plays": [friendPlay(address)], "beatYou": []},
        "/api/v1/headset/players": {"players": [{"id": "dan1", "name": "Dan", "relation": "sent"}]},
        "/api/v1/headset/score-link": {"sent": sentDare(address)},
    }


def headOfPlay(body: bytes) -> dict:
    if not body.startswith(b"ACRP\x01\x00"):
        return {}
    content = zlib.decompress(body[8:], wbits=-zlib.MAX_WBITS)
    headBytes = int.from_bytes(content[:4], "little")
    return json.loads(content[4 : 4 + headBytes])


class Site(BaseHTTPRequestHandler):
    claims = 0
    lastPlay = b""

    def log_message(self, format: str, *arguments: object) -> None:
        pass

    def reply(self, status: int, content: bytes | dict, headers: dict[str, str] | None = None) -> None:
        if isinstance(content, dict):
            content = json.dumps(content).encode()
        self.send_response(status)
        self.send_header("Content-Length", str(len(content)))
        for name, value in (headers or {}).items():
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(content)

    def address(self) -> str:
        return f"http://{self.headers['Host']}"

    def isSignedIn(self) -> bool:
        return self.headers["Authorization"] == f"Bearer {token}"

    def do_GET(self) -> None:
        url = urlsplit(self.path)
        if self.headers["User-Agent"] != "AutoChart" or self.headers["Cookie"]:
            self.reply(400, {})
        elif url.path == "/api/v1/levels":
            self.answerSearch(parse_qs(url.query))
        elif url.path == "/api/v1/levels/ab1/leaderboard":
            self.answerBoard(parse_qs(url.query))
        elif url.path == "/api/v1/levels/ab1/ghosts":
            self.reply(200, {"friends": [opponent("p1", "Ben")], "others": [opponent("p2", "Eve")]})
        elif url.path in ("/api/v1/plays/p1/replay", "/api/v1/score-links/d1/replay") and Site.lastPlay:
            self.reply(200, Site.lastPlay)
        elif url.path == "/api/v1/challenge":
            self.reply(200, {"challenge": challenge(self.address())})
        elif url.path == "/api/files/moved.jpg":
            self.reply(302, {}, {"Location": "/api/files/cover.jpg"})
        elif url.path in files:
            self.reply(200, files[url.path])
        elif url.path.startswith("/api/v1/headset"):
            self.answerHeadset(url.path)
        else:
            self.reply(404, {})

    def answerSearch(self, parameters: dict[str, list[str]]) -> None:
        query = parameters.get("query", [""])[0]
        if query == "slow":
            time.sleep(1)
        self.reply(200, levelsFor(self.address(), query), {"Set-Cookie": "session=1"})

    def answerBoard(self, parameters: dict[str, list[str]]) -> None:
        if parameters["difficulty"] != ["Hard"]:
            self.reply(404, {})
            return
        board = {
            "stars": 3.5,
            "places": [{"place": 1, "playerName": "Mia", "accuracy": 0.94318, "isBeingChecked": False}],
        }
        if self.isSignedIn():
            board["own"] = {"place": 12, "playerName": "Me", "accuracy": 0.5, "isBeingChecked": True}
        self.reply(200, board)

    def answerHeadset(self, path: str) -> None:
        answers = accountAnswers(self.address())
        if not self.isSignedIn():
            self.reply(401, {})
        elif path == "/api/v1/headset/songs/s1":
            self.reply(200, song)
        elif path in answers:
            self.reply(200, answers[path])
        else:
            self.reply(404, {})

    def do_POST(self) -> None:
        body = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path == "/api/v1/headset-links":
            link = {"code": "ABCD2345", "secret": "s1", "expiresInSeconds": 600, "pollSeconds": 2}
            self.reply(201, link)
        elif self.path == "/api/v1/headset-links/claim":
            self.answerClaim(json.loads(body))
        elif not self.isSignedIn():
            self.reply(401, {})
        elif self.path == "/api/v1/headset/plays/tickets":
            self.reply(200, {"tickets": ["t1", "t2"]})
        elif self.path == "/api/v1/headset/plays":
            Site.lastPlay = body
            self.answerPlay(headOfPlay(body))
        elif self.path == "/api/v1/headset/challenge/vote":
            self.answerVote(json.loads(body))
        elif self.path == "/api/v1/headset/friends/dan1":
            self.reply(200, {"relation": {"add": "sent", "remove": "none"}[json.loads(body)["action"]]})
        elif self.path == "/api/v1/headset/score-links":
            self.reply(200, {"path": "/beat/abc"})
        else:
            self.reply(200, {})

    # The code was entered after the first question.
    def answerClaim(self, request: dict) -> None:
        if request["secret"] != "s1":
            self.reply(410, {})
            return
        Site.claims += 1
        if Site.claims == 1:
            self.reply(202, {})
            return
        self.reply(200, {"token": token, "accountName": "Mia"})

    def answerVote(self, request: dict) -> None:
        if request["levelId"] == "ab1":
            self.reply(200, {"vote": "ab1"})
            return
        self.reply(403, {"message": "You cannot vote for your own level"})

    def answerPlay(self, head: dict) -> None:
        isRight = (
            head.get("levelHash") == hashlib.sha256(archive).hexdigest()
            and head["difficulty"] == "Hard"
            and head["modVersion"].endswith("for PC")
            and head["ticket"] == "t1"
        )
        if isRight:
            self.reply(201, {})
            return
        self.reply(422, {})


def main() -> None:
    server = ThreadingHTTPServer(("127.0.0.1", 0), Site)
    addressFile = Path(sys.argv[1])
    unfinished = addressFile.with_suffix(".new")
    unfinished.write_text(f"http://127.0.0.1:{server.server_port}")
    unfinished.rename(addressFile)
    server.serve_forever()


main()
