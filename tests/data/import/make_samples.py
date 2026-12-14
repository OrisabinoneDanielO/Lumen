#!/usr/bin/env python3
"""Writes the sample song files in this folder (public-domain hymns only), in
the layout each program documents. Run from anywhere: python3 make_samples.py"""
import os

here = os.path.dirname(os.path.abspath(__file__))


def write(path, data, mode="w"):
    full = os.path.join(here, path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    if mode == "w":
        with open(full, "w", encoding="utf-8", newline="") as f:
            f.write(data)
    else:
        with open(full, "wb") as f:
            f.write(data)


write("opensong/amazing-grace.xml", """<?xml version="1.0" encoding="UTF-8"?>
<song>
  <title>Amazing Grace</title>
  <author>John Newton and Edwin Excell</author>
  <copyright>Public Domain</copyright>
  <presentation>V1 C V2 C</presentation>
  <ccli>22025</ccli>
  <aka>New Britain</aka>
  <key>G</key>
  <lyrics>[V1]
 Amazing grace, how sweet the sound,
.G        C      G
 That saved a wretch like me.
;a comment
---
 I once was lost, but now am found,
 Was blind, but now I see.
[C]
 Praise God, praise God,
 His grace abounds.
[V2]
 'Twas grace that taught my heart to fear,
 And grace my fears relieved.</lyrics>
</song>
""")

write("ccli/amazing-grace.usr", """[S A22025]
Type=SongSelect Song
Version=3
Title=Amazing Grace
Author=John Newton | Edwin Excell
Copyright=Public Domain
Admin=Public Domain
Themes=Grace
Keys=G
Fields=Verse 1/tChorus/tVerse 2
Words=Amazing grace, how sweet the sound/nThat saved a wretch like me/tPraise God, praise God/nHis grace abounds/t'Twas grace that taught my heart to fear/nAnd grace my fears relieved
""")

write("ccli/amazing-grace-export.txt", """Amazing Grace

Verse 1
Amazing grace, how sweet the sound
That saved a wretch like me

Chorus
Praise God, praise God
His grace abounds

Verse 2
'Twas grace that taught my heart to fear
And grace my fears relieved

John Newton | Edwin Excell

CCLI Song # 22025
Public Domain
For use solely with the SongSelect Terms of Use. All rights reserved. www.ccli.com
CCLI License # 123456
""")

# Windows-1252, CRLF (how SongBeamer writes it).
sng = "\r\n".join([
    "#LangCount=1", "#Title=Amazing Grace", "#Author=John Newton", "#(c)=Public Domain",
    "#CCLI=22025", "#VerseOrder=Verse 1,Chorus,Verse 2,Chorus", "#Version=3",
    "---", "Verse 1", "Amazing grace, how sweet the sound", "That saved a wretch like me",
    "---", "I once was lost, but now am found", "Was blind, but now I see",
    "---", "Chorus", "Praise God, praise God", "His grace abounds",
    "---", "Verse 2", "'Twas grace that taught my heart to fear", "And grace my fears relieved", ""])
write("songbeamer/amazing-grace.sng", sng.encode("cp1252"), "b")

write("zionworx/songs.csv", '''"SongID","Title","Author","Copyright","Notes","Lyrics"
"1","Amazing Grace","John Newton","Public Domain","","Amazing grace, how sweet the sound
That saved a wretch like me

'Twas grace that taught my heart to fear
And grace my fears relieved"
"2","Rock of Ages","Augustus Toplady","Public Domain","","Rock of Ages, cleft for me,
Let me hide myself in Thee"
''')

write("videopsalm/songs.json", '{"Guid":"00000000-0000-0000-0000-000000000000","Songs":[{"Text":"Amazing Grace",'
      '"Author":"John Newton","Composer":"Edwin Excell","Copyright":"Public Domain","CCLI":"22025",'
      '"Verses":[{"ID":1,"Text":"Amazing grace, how sweet the sound\\nThat saved a wretch like me"},'
      '{"ID":2,"Text":"Praise God, praise God\\nHis grace abounds"},'
      '{"ID":3,"Text":"\'Twas grace that taught my heart to fear\\nAnd grace my fears relieved"}],'
      '"Sequence":[0,1,2,1]}]}\n')


def wow_block(lines, kind):
    out = bytes([len(lines)]) + b"\0\0\0"
    for line in lines:
        raw = line.encode("cp1252")
        out += bytes([len(raw)]) + raw + b"\0"
    return out + bytes([kind]) + b"\0\0\0"


blocks = [(["Amazing grace, how sweet the sound", "That saved a wretch like me"], 0),
          (["Praise God, praise God", "His grace abounds"], 1),
          (["'Twas grace that taught my heart to fear", "And grace my fears relieved"], 0)]
head = bytearray(82)
head[0:19] = b"WoW File\nSong Words"
head[56] = len(blocks)
head[66:82] = b"CSongDoc::CBlock"
data = bytes(head)
for i, (lines, kind) in enumerate(blocks):
    data += wow_block(lines, kind)
    if i + 1 < len(blocks):
        data += b"\0\0"
for text in ("John Newton", "Public Domain"):
    data += bytes([len(text)]) + text.encode("cp1252")
write("wow/Amazing Grace.wow-song", data, "b")
