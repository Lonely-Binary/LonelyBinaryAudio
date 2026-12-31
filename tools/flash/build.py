#!/usr/bin/env python3
"""Build every app in docs/flash/apps.json into one merged binary and an ESP Web Tools manifest,
and put them, with the page, into a folder that GitHub Pages serves.

  python3 tools/flash/build.py OUT_DIR [--only ID ...]

Needs arduino-cli with the esp32 core, this library and the libraries in docs/flash/libraries.txt
installed, and esptool (pip install esptool). No Wi-Fi name, password or other secret is ever passed
to the compiler: every binary is the plain sketch, the same for everyone.
"""
import json, os, re, shutil, subprocess, sys, datetime, glob

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CFG = json.load(open(os.path.join(ROOT, 'docs/flash/apps.json'), encoding='utf-8'))


def run(cmd):
    print('+', ' '.join(cmd), flush=True)
    return subprocess.run(cmd)


def boot_app0():
    data = subprocess.run(['arduino-cli', 'config', 'get', 'directories.data'], capture_output=True, text=True).stdout.strip()
    hits = sorted(glob.glob(os.path.join(data, 'packages/esp32/hardware/esp32/*/tools/partitions/boot_app0.bin')))
    if not hits:
        sys.exit('boot_app0.bin not found: is the esp32 core installed?')
    return hits[-1]


def changelog(path):
    """CHANGELOG.md as [{'v': '1.0.0', 'date': '2026-12-31', 'items': [...]}], newest first.
    Its top version must be the sketch's APP_VERSION, so the number on the page is the number on the board."""
    src = os.path.join(ROOT, path)
    out = []
    md = os.path.join(src, 'CHANGELOG.md')
    for line in open(md, encoding='utf-8').read().splitlines() if os.path.exists(md) else []:
        m = re.match(r'##\s+(\d+\.\d+\.\d+)\s*[·-]\s*(\d{4}-\d\d-\d\d)', line)
        if m:
            out.append({'v': m.group(1), 'date': m.group(2), 'items': []})
        elif out and line.startswith('- '):
            out[-1]['items'].append(line[2:].strip())
    ino = open(os.path.join(src, os.path.basename(src) + '.ino'), encoding='utf-8').read()
    m = re.search(r'#define\s+APP_VERSION\s+"([^"]+)"', ino)
    err = None
    if not out or not m or m.group(1) != out[0]['v']:
        err = f"{path}: APP_VERSION {m.group(1) if m else '(missing)'} does not match CHANGELOG.md {out[0]['v'] if out else '(missing)'}"
    return out, err


def build(app, out, tmp, app0, version):
    src = os.path.join(ROOT, app['path'])
    name = os.path.basename(src) + '.ino'
    opts = dict(o.split('=') for o in CFG['options'].split(','))
    opts.update(dict(o.split('=') for o in app.get('options', '').split(',') if o))
    fqbn = CFG['board'] + ':' + ','.join(f'{k}={v}' for k, v in opts.items())
    bdir = os.path.join(tmp, app['id'])
    # --library: build against this checkout, not a copy of the library installed elsewhere
    if run(['arduino-cli', 'compile', '-b', fqbn, '--library', ROOT, '--output-dir', bdir, src]).returncode:
        return 'build failed'
    fw = os.path.join(out, 'firmware', app['id'])
    os.makedirs(fw, exist_ok=True)
    # Merge only what is needed (the core's own merged.bin is padded to the full 16 MB)
    r = run([sys.executable, '-m', 'esptool', '--chip', 'esp32s3', 'merge-bin', '-o', os.path.join(fw, app['id'] + '.bin'),
             '--flash-mode', 'keep', '--flash-freq', 'keep', '--flash-size', 'keep',
             '0x0', os.path.join(bdir, name + '.bootloader.bin'),
             '0x8000', os.path.join(bdir, name + '.partitions.bin'),
             '0xe000', app0,
             '0x10000', os.path.join(bdir, name + '.bin')])
    if r.returncode:
        return 'merge failed'
    json.dump({'name': app['title'], 'version': version, 'new_install_prompt_erase': False,
               'builds': [{'chipFamily': 'ESP32-S3', 'parts': [{'path': app['id'] + '.bin', 'offset': 0}]}]},
              open(os.path.join(fw, 'manifest.json'), 'w'), indent=2)
    return None


def main():
    out = os.path.abspath(sys.argv[1])
    only = sys.argv[sys.argv.index('--only') + 1:] if '--only' in sys.argv else None
    os.makedirs(os.path.join(out, 'firmware'), exist_ok=True)
    app0 = boot_app0()
    sha = subprocess.run(['git', '-C', ROOT, 'rev-parse', '--short', 'HEAD'], capture_output=True, text=True).stdout.strip() or 'local'
    for f in ("index.html", "lockup-dark.svg"):
        shutil.copy(os.path.join(ROOT, "docs/flash", f), out)
    shutil.copytree(os.path.join(ROOT, 'docs/flash/images'), os.path.join(out, 'images'), dirs_exist_ok=True)
    # The guide for AI assistants: llms.txt is AGENTS.md itself, never a second copy kept by hand
    shutil.copy(os.path.join(ROOT, 'AGENTS.md'), os.path.join(out, 'llms.txt'))
    apps, failed = [], []
    for app in CFG['apps']:
        hist, verr = changelog(app['path'])
        if verr:
            print('::error::' + verr)
            failed.append(app['id'] + ' (version)')
        err = 'skipped' if only and app['id'] not in only else build(app, out, out + '-build', app0, hist[0]['v'] if hist else sha)
        if err and err != 'skipped':
            failed.append(app['id'])
        apps.append({'id': app['id'], 'title': app['title'], 'board': app['board'], 'text': app['text'], 'steps': app.get('steps', []),
                     'image': app.get('image'), 'tag': app.get('tag'), 'accent': app.get('accent'), 'chips': app.get('chips', []),
                     'source': app['path'], 'manifest': None if err else f"firmware/{app['id']}/manifest.json", 'status': err,
                     'version': hist[0]['v'] if hist else None, 'history': hist[:6]})
    json.dump({'built': datetime.date.today().isoformat(), 'commit': sha, 'apps': apps},
              open(os.path.join(out, 'firmware', 'index.json'), 'w'), indent=2)
    print('failed:', failed or 'none')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
