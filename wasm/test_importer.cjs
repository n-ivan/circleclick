const assert = require("node:assert/strict");
const { execFileSync } = require("node:child_process");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");

const fixtureScript = String.raw`
import pathlib
import sys
import zipfile

root = pathlib.Path(sys.argv[1])

def chart(title, art, audio="audio.mp3", mode=0):
    return f'''osu file format v14
[General]
AudioFilename: {audio}
Mode: {mode}
[Metadata]
Title: {title}
Artist: A\\B
[Events]
0,0,"{art}",0,0
[HitObjects]
256,192,1000,1,0,0:0:0:0:
'''

def archive(name, entries):
    with zipfile.ZipFile(root / name, "w") as output:
        for filename, contents in entries.items():
            output.writestr(filename, contents, zipfile.ZIP_DEFLATED if filename.endswith(".osu") else zipfile.ZIP_STORED)

entries = {
    "First.osu": chart('Track "雪🎵"\tLive', "./art/cover 雪.jpg").encode() + b"//\n",
    "Second.osu": chart("Other chart", "art/cover 雪.jpg"),
    "Third.osu": chart("Third chart", "art/alternate.png"),
    "Other Mode.osu": chart("Not playable", "unused.jpg", mode=3),
    "Missing Audio.osu": chart("Missing audio", "unused.jpg", "missing.mp3"),
    "nested/Nested.osu": chart("Nested chart", "../unused.jpg"),
    "audio.mp3": "audio",
    "art/cover 雪.jpg": "cover",
    "art/alternate.png": "alternate",
    "unused.jpg": "unused",
    "movie.MP4": "video",
    "scene.OSB": "storyboard",
}
archive("Unicode 雪.osz", entries)
archive("Traversal.osz", {**entries, "../escape": "outside"})
archive("Missing.osz", {"map.osu": entries["Missing Audio.osu"]})
archive("Encoding.osz", {**entries, "overlong.jpg": "invalid UTF-8"})
archive("Reserved.osz", {**entries, "__proto__/image.jpg": "reserved directory name"})
archive("Legacy Title.osz", {"map.osu": chart("Legacy", "").encode().replace(b"Legacy", b"Legacy\xe9"), "audio.mp3": "audio"})
file = root / "Encoding.osz"
file.write_bytes(file.read_bytes().replace(b"overlong.jpg", b"\xc0\xaferlong.jpg"))
file = root / "Corrupt.osz"
file.write_bytes((root / "Unicode 雪.osz").read_bytes().replace(b"alternatePK", b"tampered!PK", 1))
`;

async function run() {
    const createImporter = require(path.resolve(process.argv[2] ?? "build/importer.js"));
    const { FS, ccall } = await createImporter();
    const fixtures = fs.mkdtempSync(path.join(os.tmpdir(), "cc-wasm-"));
    try {
        execFileSync("python3", ["-c", fixtureScript, fixtures]);
        FS.mkdirTree("/job/input");
        for (const name of fs.readdirSync(fixtures)) {
            FS.writeFile("/job/input/" + name, fs.readFileSync(path.join(fixtures, name)));
        }
    } finally {
        fs.rmSync(fixtures, { recursive: true, force: true });
    }

    function prepare(name, skipVideo = 1, skipStoryboard = 1, output = "/job/songs") {
        return JSON.parse(ccall("cc_prepare", "string", ["string", "string", "number", "number"],
            ["/job/input/" + name, output, skipVideo, skipStoryboard]));
    }

    const name = "Unicode 雪.osz";
    const song = "/job/songs/Unicode 雪";
    const cover = song + "/art/cover 雪.jpg";
    assert.deepEqual(prepare(name), {
        songDirectory: song,
        title: 'Track "雪🎵"\tLive',
        artist: "A\\B",
        chartCount: 3,
        artworkPaths: [song + "/art/alternate.png", cover],
    });
    assert.equal(FS.readFile(song + "/audio.mp3", { encoding: "utf8" }), "audio");
    assert.equal(FS.readFile(cover, { encoding: "utf8" }), "cover");
    assert.equal(FS.analyzePath(song + "/movie.MP4").exists, false);
    assert.equal(FS.analyzePath(song + "/scene.OSB").exists, false);
    assert.match(prepare(name).error, /already exists/);

    const kept = prepare(name, 0, 0, "/job/keep").songDirectory;
    assert.equal(FS.readFile(kept + "/movie.MP4", { encoding: "utf8" }), "video");
    assert.equal(FS.readFile(kept + "/scene.OSB", { encoding: "utf8" }), "storyboard");

    assert.match(prepare("Traversal.osz").error, /Unsafe/);
    assert.match(prepare("Missing.osz").error, /chart with audio/);
    assert.match(prepare("Encoding.osz").error, /Unsafe/);
    assert.match(prepare("Reserved.osz").error, /Unsafe/);
    assert.match(prepare("Corrupt.osz").error, /extract or verify/);
    assert.deepEqual(FS.readdir("/job/songs"), [".", "..", "Unicode 雪"]);
    assert.equal(prepare("Legacy Title.osz").title, "Legacy\ufffd");
    console.log("WASM importer checks passed (metadata, MEMFS, filtering, duplicates, rejection, cleanup).");
}

run().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
