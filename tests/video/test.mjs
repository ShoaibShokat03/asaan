// `video` with a program that stands for FFmpeg (fake.an): the words that FFmpeg gets, how far it is, and the mistakes.
// With the word `real` as the last input, also with the real FFmpeg of this computer. node tests/video/test.mjs [compiler] [real]
import { spawnSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
const windows = process.platform === 'win32', real = process.argv.includes('real'), given = process.argv[2] === 'real' ? undefined : process.argv[2]
const compiler = path.resolve(given ?? (windows ? 'build/asaan.exe' : 'build/asaan')), end = windows ? '.exe' : '', here = path.resolve('tests/video')
const folder = path.resolve('build/video'), tools = path.join(folder, 'tools'), work = path.join(folder, 'work')
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(tools, { recursive: true }); fs.mkdirSync(work)
let good = 0, bad = 0
const is = (name, got, want) => { if (got === want) good++; else bad++, console.log(`FAIL ${name}\n  got  ${got}\n  want ${want}`) }
const run = (args, more = {}) => spawnSync(compiler, args, { cwd: work, encoding: 'utf8', ...more })

const fake = run(['build', path.join(here, 'fake.an'), '-o', path.join(tools, 'ffmpeg' + end)])
is('the stand-in', fake.status, 0)
fs.copyFileSync(path.join(tools, 'ffmpeg' + end), path.join(tools, 'ffprobe' + end))
const mp4 = Buffer.from('\0\0\0\x20ftypisom\0\0\0\0more', 'latin1'), sound = { index: 1, codec_type: 'audio', sample_rate: '44100' }
const put = (name, bytes, about) => { fs.writeFileSync(path.join(work, name), bytes); if (about) fs.writeFileSync(path.join(work, name + '.json'), JSON.stringify(about)) }
const film = (width, height, more = {}) => ({ index: 0, codec_name: 'h264', codec_type: 'video', width, height, disposition: { default: 1, attached_pic: 0 }, ...more })
put('film.mov', mp4, { streams: [film(1920, 1080), sound], format: { filename: 'x', duration: '12.500000', size: '7' } })
put('phone.mp4', mp4, { streams: [film(1920, 1080, { side_data_list: [{ side_data_type: 'Display Matrix', rotation: -90 }] }), sound], format: { duration: '3.0' } })
put('song.mp3', 'ID3\x03 the song, and more', { streams: [sound, film(500, 500, { disposition: { attached_pic: 1 } })], format: { duration: '200.1' } })
put('silent.mp4', mp4, { streams: [film(640, 480)], format: { duration: '3.0' } })
put('list.mp4', '#EXTM3U\nhttp://example.com/a.ts\n', { streams: [film(640, 480)] })
put('cut.mp4', mp4)
fs.copyFileSync('tests/webp/photo.png', path.join(work, 'sample.png'))
const env = { ...process.env, PATH: tools + path.delimiter + process.env.PATH }
const ran = run(['run', path.join(here, 'video.an')], { env })
is('the program', ran.stdout.replaceAll('\r', '') + ran.stderr, `1920 x 1080, 12.5 seconds, sound: true
upright: 1080 x 1920
a song: 0, true
[0, 16, 40, 100]
picture: 61 x 45
["big.mp4", "cut.mp4", "film.mov", "film.mov.json", "film.mp3", "list.mp4", "list.mp4.json", "part.webm", "phone.mp4", "phone.mp4.json", "sample.png", "silent.mp4", "silent.mp4.json", "small.mp4", "song.mp3", "song.mp3.json", "steps.mp4", "words.txt"]
\`song.mp3\` has no picture, only sound. Use: video.sound
The new film must end with .mp4 or .webm
\`film.mov\` has only 12.5 seconds
The new file needs another name than the old one
The new file needs another name than the old one
FFmpeg could not do this: Error: Invalid data found
  in ${path.join(here, 'fake.an')}, line 22
\`silent.mp4\` has no sound
\`list.mp4\` is not a film or sound that Asaan knows: mp4, mov, webm, mkv, avi, mpeg, mp3, m4a, wav, ogg or flac
\`cut.mp4\` is broken or not complete
The file \`none.mp4\` was not found
false
`)
is('a page with a film', run(['check', path.join(here, 'page.an')]).status, 0)
const words = fs.readFileSync(path.join(work, 'words.txt'), 'utf8').split('\n')
const line = name => words.find(w => w.endsWith('file:' + name) && !w.includes('-show_streams')) ?? ''
is('looking', words[0], '-v error -f mov -protocol_whitelist file -show_streams -show_format -of json file:film.mov')
is('smaller', line('small.mp4'), '-nostdin -v error -y -ss 0 -f mov -protocol_whitelist file -i file:film.mov -map_metadata -1 -map 0:v:0 -map 0:a:0? -vf scale=1280:720 -pix_fmt yuv420p -c:v libx264 -preset veryfast -crf 24 -c:a aac -b:a 128k -movflags +faststart -f mp4 file:small.mp4')
is('a part', line('part.webm').includes('-ss 2.5 -t 4 ') && line('part.webm').includes('scale=502:282') && line('part.webm').includes('-crf 24 '), true)
is('never bigger', line('big.mp4').includes('scale=1920:1080'), true)

if (real) {
  fs.rmSync(work, { recursive: true, force: true }); fs.mkdirSync(work)
  const made = spawnSync('ffmpeg', ['-v', 'error', '-f', 'lavfi', '-i', 'testsrc=size=640x360:rate=25:duration=4', '-f', 'lavfi', '-i', 'sine=duration=4', '-shortest', 'film.mov'], { cwd: work, encoding: 'utf8' })
  is('making a film', made.stderr, '')
  fs.writeFileSync(path.join(work, 'real.an'), `async fn show(name: string) fails { let v = try await video.read(name), print("{name} {v.width} x {v.height} {round(v.seconds)} {v.hasSound}") }
`.replace('), print', ')\n  print').replace('fails { let', 'fails {\n  let').replace(' }\n', '\n}\n') + `try await show("film.mov")
try await video.convert("film.mov", to: "a.mp4", height: 180, onProgress: (percent) => { })
try await show("a.mp4")
try await video.convert("film.mov", to: "b.webm", width: 200, seconds: 2.0)
try await show("b.webm")
let picture = try await video.picture("film.mov", second: 2.0)
print("{picture.width} x {picture.height}")
for name in ["c.mp3", "c.m4a", "c.ogg", "c.wav"] {
  try await video.sound("film.mov", to: name)
  try await show(name)
}
`)
  const all = run(['run', 'real.an'])
  is('the real FFmpeg', all.stdout.replaceAll('\r', '') + all.stderr, `film.mov 640 x 360 4.0 true
a.mp4 320 x 180 4.0 true
b.webm 200 x 112 2.0 true
640 x 360
c.mp3 0 x 0 4.0 true
c.m4a 0 x 0 4.0 true
c.ogg 0 x 0 4.0 true
c.wav 0 x 0 4.0 true
`)
}
console.log(`${good} good, ${bad} bad${real ? '' : ' (with a stand-in for FFmpeg)'}`)
process.exit(bad ? 1 : 0)
