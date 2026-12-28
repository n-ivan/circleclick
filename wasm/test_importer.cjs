const assert = require("node:assert/strict");
const { createRequire } = require("node:module");
const path = require("node:path");

const { zipSync } = createRequire(path.join(__dirname, "../web/package.json"))("fflate");
const unicodeArchive = "Unicode 雪.osz";

function chart(title, art, audio = "audio.mp3", mode = 0) {
    return `osu file format v14
[General]
AudioFilename: ${audio}
Mode: ${mode}
[Metadata]
Title: ${title}
Artist: A\\B
[Events]
0,0,"${art}",0,0
Video,-250,"movie.MP4"
[HitObjects]
256,192,1000,1,0,0:0:0:0:
`;
}

function archive(entries) {
    return zipSync(Object.fromEntries(Object.entries(entries).map(([name, contents]) => [
        name, [Buffer.from(contents), { level: name.endsWith(".osu") ? 6 : 0 }],
    ])));
}

function patchArchive(bytes, before, after, expectedCount) {
    const original = Buffer.from(before, "latin1");
    const replacement = Buffer.from(after, "latin1");
    assert.equal(original.length, replacement.length);
    const patched = Buffer.from(bytes);
    let count = 0;
    for (let offset = patched.indexOf(original); offset !== -1;
         offset = patched.indexOf(original, offset + original.length)) {
        replacement.copy(patched, offset);
        ++count;
    }
    assert.equal(count, expectedCount, `Unexpected number of ZIP matches for ${before}`);
    return patched;
}

function fixtures() {
    const entries = {
        "First.osu": chart('Track "雪🎵"\tLive', "./art/cover 雪.jpg") + "//\n",
        "Second.osu": chart("Other chart", "art/cover 雪.jpg"),
        "Third.osu": chart("Third chart", "art/alternate.png"),
        "Other Mode.osu": chart("Not playable", "unused.jpg", "audio.mp3", 3),
        "Missing Audio.osu": chart("Missing audio", "unused.jpg", "missing.mp3"),
        "nested/Nested.osu": chart("Nested chart", "../unused.jpg"),
        "audio.mp3": "audio",
        "art/cover 雪.jpg": "cover",
        "art/alternate.png": "alternate image",
        "unused.jpg": "unused",
        "movie.MP4": "video",
        "scene.OSB": "storyboard",
    };
    const valid = archive(entries);
    const encoding = archive({ ...entries, "overlong.jpg": "invalid UTF-8" });
    return {
        [unicodeArchive]: valid,
        "Traversal.osz": archive({ ...entries, "../escape": "outside" }),
        "Missing.osz": archive({ "map.osu": entries["Missing Audio.osu"] }),
        // Keep the local and central names identical so validation reaches the UTF-8 check.
        "Encoding.osz": patchArchive(encoding, "overlong.jpg", "\xc0\xaferlong.jpg", 2),
        "Reserved.osz": archive({ ...entries, "__proto__/image.jpg": "reserved directory name" }),
        "Legacy Title.osz": archive({
            "map.osu": Buffer.from(chart("Legacy\xe9", ""), "latin1"),
            "audio.mp3": "audio",
        }),
        // Alter a stored asset while leaving its recorded CRC intact.
        "Corrupt.osz": patchArchive(valid, "alternate image", "tampered! image", 1),
    };
}

async function run() {
    const createImporter = require(path.resolve(process.argv[2] ?? "build/importer.js"));
    const { FS, ccall } = await createImporter();
    FS.mkdirTree("/job/input");
    for (const [name, bytes] of Object.entries(fixtures()))
        FS.writeFile("/job/input/" + name, bytes);

    function prepare(name, skipVideo = 1, skipStoryboard = 1, output = "/job/songs") {
        return JSON.parse(ccall("cc_prepare", "string", ["string", "string", "number", "number"],
            ["/job/input/" + name, output, skipVideo, skipStoryboard]));
    }

    const name = unicodeArchive;
    const song = "/job/songs/Unicode 雪";
    const cover = song + "/art/cover 雪.jpg";
    assert.deepEqual(prepare(name), {
        songDirectory: song,
        title: 'Track "雪🎵"\tLive',
        artist: "A\\B",
        chartCount: 3,
        artworkPaths: [song + "/art/alternate.png", cover],
        videoPaths: [],
    });
    assert.equal(FS.readFile(song + "/audio.mp3", { encoding: "utf8" }), "audio");
    assert.equal(FS.readFile(cover, { encoding: "utf8" }), "cover");
    assert.equal(FS.analyzePath(song + "/movie.MP4").exists, false);
    assert.equal(FS.analyzePath(song + "/scene.OSB").exists, false);
    assert.match(prepare(name).error, /already exists/);

    const withVideo = prepare(name, 0, 0, "/job/keep");
    const kept = withVideo.songDirectory;
    assert.deepEqual(withVideo.videoPaths, [kept + '/movie.MP4']);
    assert.equal(FS.readFile(kept + "/movie.MP4", { encoding: "utf8" }), "video");
    assert.equal(FS.readFile(kept + "/scene.OSB", { encoding: "utf8" }), "storyboard");

    FS.writeFile("/job/input/Skin.osk", archive({ "Skin.INI": "[General]\nName: \"Neon\"\nAuthor: 雪\n",
        "cursor@2x.png": "cursor", "applause.ogg": "sound" }));
    assert.deepEqual(prepare("Skin.osk", 1, 1, "/job/skins"), {
        songDirectory: "/job/skins/Skin", title: '"Neon"', artist: "雪", chartCount: 0, artworkPaths: [], videoPaths: [],
    });
    assert.deepEqual(FS.readdir("/job/skins/Skin").sort(), [".", "..", "Skin.INI", "cursor@2x.png"]);

    assert.match(prepare("Traversal.osz").error, /Unsafe/);
    assert.match(prepare("Missing.osz").error, /chart with audio/);
    assert.match(prepare("Encoding.osz").error, /Unsafe/);
    assert.match(prepare("Reserved.osz").error, /Unsafe/);
    assert.match(prepare("Corrupt.osz").error, /extract or verify/);
    assert.deepEqual(FS.readdir("/job/songs"), [".", "..", "Unicode 雪"]);
    assert.equal(prepare("Legacy Title.osz").title, "Legacy\ufffd");
    console.log("WASM importer checks passed (metadata, MEMFS, filtering, skins, duplicates, rejection, cleanup).");
}

run().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
