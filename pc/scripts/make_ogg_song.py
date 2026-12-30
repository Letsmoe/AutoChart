"""Makes an Ogg Vorbis song with a picture inside: make_ogg_song.py <wav> <png> <ogg>. ffmpeg cannot add the picture."""

import base64
import subprocess
import sys

from mutagen.flac import Picture
from mutagen.oggvorbis import OggVorbis

tone, picturePath, destination = sys.argv[1:]
subprocess.run(["ffmpeg", "-nostdin", "-y", "-v", "error", "-i", tone, "-c:a", "libvorbis", destination], check=True)

picture = Picture()
picture.type = 3
picture.mime = "image/png"
with open(picturePath, "rb") as file:
    picture.data = file.read()

song = OggVorbis(destination)
song["metadata_block_picture"] = [base64.b64encode(picture.write()).decode("ascii")]
song.save()
