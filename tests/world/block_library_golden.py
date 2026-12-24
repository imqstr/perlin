import hashlib, json, os, shutil, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
exe, golden_path = sys.argv[1], sys.argv[2]
update = len(sys.argv) > 3 and sys.argv[3] == '--update'
resources = os.path.join(here, '..', '..', 'resources')
seeds = [(1, False), (2, False), (3, False), (4, True), (5, True), (6, False), (7, True), (9, True), (13, False), (45, True)]


def run(seed, pack, work):
    root = os.path.join(work, 's%d' % seed)
    subprocess.check_call([sys.executable, '-I', os.path.join(here, 'block_library_fixtures.py'), str(seed), root])
    data = os.path.join(root, 'data')
    os.makedirs(data)
    env = dict(os.environ, PERLIN_RESOURCES=resources, PERLIN_DATA_DIR=data)
    args = [exe, root, os.path.join(root, 'perlin')] + (['pack'] if pack else [])
    out = subprocess.run(args, env=env, check=True, capture_output=True, text=True).stdout
    kept = [line for line in out.splitlines() if not line.startswith('[')]
    evidence = os.path.join(os.getcwd(), "block_library_golden_evidence", str(seed) + ("+pack" if pack else ""))
    os.makedirs(evidence, exist_ok=True)
    with open(os.path.join(evidence, "dump.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(kept))
    digest = hashlib.sha256('\n'.join(kept).encode())
    with open(os.path.join(data, 'blocks.log'), 'rb') as f:
        content = f.read()
        digest.update(content)
        with open(os.path.join(evidence, "blocks.log"), "wb") as output: output.write(content)
    for name in ('blocks.json', 'shapes.json'):
        path = os.path.join(root, 'perlin', name)
        if os.path.exists(path): shutil.copyfile(path, os.path.join(evidence, name))
        digest.update(open(path, 'rb').read() if os.path.exists(path) else b'-')
    return digest.hexdigest()


if golden_path == '--liquids':
    with tempfile.TemporaryDirectory() as work:
        root = os.path.join(work, 'liquids')
        subprocess.check_call([sys.executable, '-I', os.path.join(here, 'block_library_fixtures.py'), '2', root, '--liquids'])
        env = dict(os.environ, PERLIN_RESOURCES=resources, PERLIN_DATA_DIR=os.path.join(root, 'data'))
        subprocess.check_call([exe, root, os.path.join(root, 'perlin'), '--liquids'], env=env)
    sys.exit(0)


with tempfile.TemporaryDirectory() as work:
    got = {'%d%s' % (s, '+pack' if p else ''): run(s, p, work) for s, p in seeds}
if update:
    json.dump(got, open(golden_path, 'w'), indent=1, sort_keys=True)
    print('updated', golden_path)
    sys.exit(0)
want = json.load(open(golden_path))
bad = [k for k in got if want.get(k) != got[k]]
for k in bad:
    print('MISMATCH', k, 'expected', want.get(k), 'actual', got[k])
if bad:
    candidate = os.path.join(os.getcwd(), 'block_library_golden.candidate.json')
    with open(candidate, 'w') as f:
        json.dump(got, f, indent=1, sort_keys=True)
        f.write('\n')
    print('Candidate hashes for review (golden unchanged):', candidate)
print('block_library_golden', 'FAILED' if bad else 'passed')
sys.exit(1 if bad else 0)
