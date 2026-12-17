"""Alpha51 session launcher for a built PortalRTX Alpha34 installation."""
from __future__ import annotations

import argparse
import csv
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import uuid
import zipfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
RECEIPT = 'Alpha33-build.json'
PROFILES = {25: (HERE / 'alpha50.spv', '98edddf46c0875156a14b67ae5539472fc4ff467acd38beb7b9e634b1fabaf12')}
SHADER, SHADER_SHA = PROFILES[25]
# Name: (prediction lead, minimum wake lead) in microseconds.
TIMINGS = {'baseline': (2600,1400), 'predict': (3200,1400), 'late': (2600,1200)}
IDENTITY = (HERE / 'alpha50_identity.spv', '2fe0895fb3f12c27c04997a6c14e58febd161a536f192b78234fb8035f30e07e')
KNOWN_DLL = '9425f0c7f69f8b913a2a07f8fe6b7fce66179405bbac127a5edeaab51a89b9af'
KNOWN_HELPER = 'cc457093eaec2512652a93ad1808151ac8beea661d6bf2a5c664fd9116ce8066'
BASELINE = {
    'src/dxvk/rtx_render/rtx_reflex2_test08.inl': '5b2ebdd3a2b3735b7efe8d0b5a4669d414f2487201363f0c09e586cbce24c2bb',
    'src/dxvk/rtx_render/rtx_dlfg.cpp': 'e5acd9e365ed70e40bebc61b5d1d43636df3582b60e7ede15abc5357f297b7e9',
    'src/dxvk/rtx_render/rtx_dlfg.h': 'ff86f359edd6699272e10db418d32ec23f2e277640b089aa2c80e15808b309b1',
    'src/vulkan/vulkan_presenter.cpp': '24169c8c2a509ae26a3c2e5278867543f3f13cb4472e9be214de117ea7768c0b',
}
CAMERA = {
    'bin/engine.dll': '86dd359547f456796dfd1b283cd12476ce5300687ed54844a6100c4819668292',
    'bin/inputsystem.dll': '277c37af19914d2754d901b9547e0c391e49f79716cae8b7c23a3514bebe1ba3',
    'portal_rtx/bin/client.dll': 'f3178aa58d695f997880014ae7e9b1054f03b9accc7caddebc9f2a6ae327ff44',
}
DEFAULT_GAME = Path(os.environ.get('PORTALRTX_GAME_DIR', str(Path.home() / 'PortalRTX')))
LAST_BASE = Path(os.environ.get('PORTALRTX_ALPHA34_DIR', str(HERE.parent / 'PortalRTX_Alpha34')))


def say(s):
    print(s, flush=True)


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def verify(path, expected):
    if not path.is_file():
        raise RuntimeError('Missing file ' + str(path))
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024*1024), b''):
            h.update(block)
    if not expected or h.hexdigest() != expected:
        raise RuntimeError(f'Hash mismatch for {path}\nExpected {expected}\nFound {h.hexdigest()}')


def is_base(folder):
    return (folder / RECEIPT).is_file() and (folder / 'Alpha25Mouse.exe').is_file()


def choose_base(explicit=None):
    if explicit:
        candidate = Path(explicit).resolve()
        if candidate.is_file():
            candidate = candidate.parent
        if is_base(candidate):
            return candidate
        raise RuntimeError('Select the built Alpha34 folder with Alpha33-build.json and Alpha25Mouse.exe')
    nearby = [HERE] + list(HERE.parents)[:4]
    for parent in nearby:
        if is_base(parent):
            return parent
        options = [parent / 'PortalRTX_Alpha34']
        if parent != Path(parent.anchor):
            try:
                options.extend(parent.glob('*Alpha34*/PortalRTX_Alpha34'))
                options.extend(parent.glob('*Alpha34*'))
            except OSError:
                pass
        hits = list(dict.fromkeys(p.resolve() for p in options if is_base(p)))
        if len(hits) == 1:
            return hits[0]
        if hits:
            for p in hits:
                say('Found ' + str(p))
            break
    else:
        if is_base(LAST_BASE):
            return LAST_BASE
    answer = input('Paste your built PortalRTX_Alpha34 folder or press Enter to cancel > ').strip().strip('"')
    if not answer:
        raise RuntimeError('Cancelled before launch.')
    return choose_base(answer)


def game_folder(base, explicit=None):
    config = base / 'alpha33-config.json'
    config_data = read_json(config) if config.is_file() else {}
    game = Path(explicit or config_data.get('game') or DEFAULT_GAME).resolve()
    if not (game / 'hl2.exe').is_file() and not explicit:
        answer = input('Paste the PortalRTX game folder containing hl2.exe > ').strip().strip('"')
        if answer:
            game = Path(answer).resolve()
    if not (game / 'hl2.exe').is_file():
        raise RuntimeError('Missing hl2.exe in ' + str(game))
    return game


def choose_alpha48(base, game, explicit=None):
    def matches(folder):
        try:
            info = read_json(folder / 'Alpha48-install.json')
            return (info['phase'] == 'installed' and Path(info['base']).resolve() == base
                    and Path(info['game']).resolve() == game)
        except (OSError, ValueError, KeyError, TypeError):
            return False
    if explicit:
        folder = Path(explicit).resolve()
        if folder.is_file():
            folder = folder.parent
        if not matches(folder):
            raise RuntimeError('Select your installed Alpha48 folder containing Alpha48-install.json.')
        return folder
    hits = set()
    for root in [HERE, *list(HERE.parents)[:3], base, base.parent]:
        for folder in [root, root/'PortalRTX_Alpha50',
                       root/'PortalRTX_Alpha50_Coverage_Safe_Test'/'PortalRTX_Alpha50']:
            if matches(folder):
                hits.add(folder.resolve())
    if len(hits) == 1:
        return hits.pop()
    answer = input('Paste your installed Alpha48 folder containing Alpha48-install.json > ').strip().strip('"')
    if not answer:
        raise RuntimeError('Cancelled before launch.')
    return choose_alpha48(base,game,answer)


def validate_alpha48(base, game, alpha48):
    info = read_json(alpha48/'Alpha48-install.json')
    if info['phase'] != 'installed' or Path(info['base']).resolve() != base or Path(info['game']).resolve() != game:
        raise RuntimeError('Alpha48 installation journal does not match selected installation.')
    rec = read_json(base/RECEIPT)
    if rec['dll'] != info['base_dll'] or rec['helper'] != info['helper']:
        raise RuntimeError('Alpha34 receipt changed.')
    previous = Path(info['previous_journal']).resolve()
    if previous.name != 'Alpha42-install.json' or info['previous_version'] != 'Alpha42':
        raise RuntimeError('Unexpected Alpha48 predecessor.')
    verify(previous,info['previous_journal_sha'])
    verify(game/'bin/.trex/d3d9.dll',info['after_dll'])
    verify(base/'Alpha25Mouse.exe',info['helper'])
    for name,digest in CAMERA.items():
        verify(game/name,digest)
    for shader,digest in [*PROFILES.values(), IDENTITY]:
        verify(shader,digest)
    return dict(rec,dll=info['after_dll'])


def require_game_closed():
    cmd = Path(os.environ['SystemRoot']) / 'System32' / 'tasklist.exe'
    result = subprocess.run([str(cmd), '/FI', 'IMAGENAME eq hl2.exe', '/FO', 'CSV', '/NH'],
                            capture_output=True, text=True, errors='replace', check=True)
    if any(row and row[0].casefold() == 'hl2.exe' for row in csv.reader(result.stdout.splitlines())):
        raise RuntimeError('Close Portal RTX and any running hl2.exe before launching Alpha51.')


def environment(game, logdir, mapping):
    # Same rotation, pacing, input and presentation choices as Alpha39.
    env = os.environ.copy()
    env.update({
        'SteamAppId':'2012840', 'SteamGameId':'2012840',
        'PORTALRTX_REFLEX2_ALPHA03':'1', 'PORTALRTX_REFLEX2_TEST08B':'1',
        'PORTALRTX_REFLEX2_ALPHA19_LAUNCH':'1', 'PORTALRTX_REFLEX2_ALPHA22_LAUNCH':'1',
        'PORTALRTX_REFLEX2_ALPHA33_LAUNCH':'1', 'PORTALRTX_ALPHA21_DUAL_AXIS':'1',
        'PORTALRTX_ALPHA21_BOUNDED_TURNS':'1', 'PORTALRTX_ALPHA20_SOFT_RECTS':'1',
        'PORTALRTX_ALPHA25_ADAPTIVE_WAKE':'1', 'PORTALRTX_ALPHA25_MAX_WAKE_US':'3500',
        'PORTALRTX_ALPHA25_IPC_CACHE':'1', 'PORTALRTX_ALPHA25_FOCUS_GRACE_MS':'45',
        'PORTALRTX_ALPHA22_PRED_US':'2600', 'PORTALRTX_ALPHA22_WAKE_US':'1400',
        'PORTALRTX_ALPHA22_CAP_CENTIDEG':'85', 'PORTALRTX_ALPHA19_PERSIST_GAIN':'1',
        'PORTALRTX_REFLEX2_TEST08B_OUT':str(logdir),
        'PORTALRTX_REFLEX2_ALPHA03_SPLIT':'0', 'PORTALRTX_REFLEX2_ALPHA14_RAW':mapping,
        'PORTALRTX_REFLEX2_ALPHA02_RAW':'', 'PORTALRTX_REFLEX2_ALPHA02':'0',
        'PORTALRTX_REFLEX2_LATENCY_HUD':'1', 'PORTALRTX_REFLEX2_ALPHA04_QUEUE':'1',
        'PORTALRTX_REFLEX2_ALPHA04_PACER':'1', 'PORTALRTX_REFLEX2_ALPHA05_SINGLE':'0',
        'PORTALRTX_REFLEX2_ALPHA06':'1', 'PORTALRTX_REFLEX2_ALPHA06_ROOT':str(game),
        'PORTALRTX_REFLEX2_ALPHA06_MODE':'2', 'PORTALRTX_REFLEX2_ALPHA07_POOL':'8',
        'PORTALRTX_REFLEX2_ALPHA07_INPUT':'1', 'PORTALRTX_REFLEX2_ALPHA08_REFRESH':'1',
        'PORTALRTX_REFLEX2_ALPHA09':'1', 'PORTALRTX_REFLEX2_ALPHA09_AHEAD_TENTHS':'5',
        'PORTALRTX_REFLEX2_ALPHA14_PACE':'1', 'PORTALRTX_REFLEX2_ALPHA14_TURNS':'1',
        'PORTALRTX_REFLEX2_ALPHA14_WIDE':'1', 'PORTALRTX_REFLEX2_ALPHA14_ALIGN':'1',
        'PORTALRTX_REFLEX2_ALPHA16_EARLY':'0', 'PORTALRTX_ALPHA17_ROTATION':'1',
        'PORTALRTX_ALPHA33_PRESENT_MODE':'FIFO', 'PORTALRTX_ALPHA33_SYNC':'1',
        'PORTALRTX_ALPHA17_SPV':str(SHADER), 'DXVK_LOG_PATH':str(logdir), 'DXVK_LOG_LEVEL':'info',
    })
    env['DXVK_CONFIG'] = env.get('DXVK_CONFIG', '') + '\nd3d9.presentInterval = 1\n'
    for axis in ('YAW','PITCH'):
        env.pop('PORTALRTX_ALPHA17_' + axis + '_DEG_PER_COUNT', None)
    return env


# These signs match the Alpha39 pose samples. Consecutive camera angles in
# gameplay were on a 0.066 degree lattice. This is an estimate of user gain.
YAW = -0.066
PITCH = 0.066


def calibration(game, auto_gain=False):
    if auto_gain:
        return False, 'Auto gain requested'
    # Read explicit numeric assignments only. Never execute console commands
    # or modify game files. Console changes made later are not visible here.
    pattern = re.compile(
        r'^\s*"?(sensitivity|m_yaw|m_pitch|m_customaccel|m_filter)"?\s+'
        r'"?([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)"?\s*(?://.*)?$', re.I)
    cfg = game / 'portal_rtx' / 'cfg'
    values = {}
    for name in ('config.cfg', 'autoexec.cfg'):
        path = cfg / name
        if path.is_file():
            try:
                for line in path.read_text(encoding='utf-8-sig', errors='replace').splitlines():
                    match = pattern.fullmatch(line)
                    if match:
                        values[match[1].lower()] = float(match[2])
            except (OSError,ValueError):
                return False, 'Could not check the local mouse settings'
    if values.get('m_customaccel', 0) != 0 or values.get('m_filter', 0) != 0:
        return False, 'Found acceleration or filtering in the game config'
    sens = values.get('sensitivity', 3.0)
    yaw = -sens * values.get('m_yaw', 0.022)
    pitch = sens * values.get('m_pitch', 0.022)
    if not (abs(yaw-YAW)<0.00005 and abs(pitch-PITCH)<0.00005):
        return False, 'Local settings differ from the recorded Alpha39 session'
    return True, 'Using the estimate from your Alpha39 gameplay angles'


def gain_report(lines, current):
    # Log the renderer's own mode and observed values. Mismatches are visible
    # even if the launcher successfully started hl2.exe.
    summary = ['Requested gain   ' + current.get('gain_mode','unknown')]
    mode = [s for s in lines if '[ALPHA17] MODE=' in s]
    summary.append(mode[-1] if mode else 'No renderer gain mode line found.')
    poses = [s for s in lines if '[ALPHA17] POSE ' in s]
    for axis, expected in [('yaw',YAW),('pitch',PITCH)]:
        values = []
        for line in poses:
            m = re.search(r'\b'+axis+r'_gain_deg=([^\s]+)',line)
            if m:
                try:
                    values.append(float(m[1]))
                except ValueError:
                    pass
        if values:
            summary.append(f'{axis} gain range   {min(values):.6f} to {max(values):.6f} deg/count in {len(values)} samples')
            if current.get('gain_mode') == 'fixed' and any(abs(v-expected)>0.00001 for v in values):
                summary.append('WARNING  Renderer samples differ from the requested '+axis+' gain.')
        else:
            summary.append('No sampled '+axis+' gain found.')
    return summary


def timing_lines(lines, label):
    # Read only data already logged by the renderer. No queries during gameplay.
    reports = []
    spans = []
    for line in lines:
        if '[ALPHA14] GPU_SAMPLE ' not in line:
            continue
        m = re.search(r'\breport_to_end_us=(\d+)\s+marker_span_us=(\d+)\b', line)
        if m:
            reports.append(int(m.group(1)))
            spans.append(int(m.group(2)))
    if not reports:
        return [label + ' has no GPU timing samples.']
    def distribution(samples):
        x = sorted(samples)
        p95 = x[(95 * len(x) - 1) // 100]
        return f'median {statistics.median(x)/1000:.3f} ms, p95 {p95/1000:.3f} ms'
    return [f'{label}   {len(reports)} logged samples',
            '  Mouse report to GPU end   ' + distribution(reports),
            '  Warp GPU marker span      ' + distribution(spans)]


def previous_timings(current, base=None, alpha48=None):
    # Compare user-confirmed Alpha50 (25% reserve) if logs are available.
    roots = [HERE.parent,HERE.parent.parent]
    if base is not None:
        roots.extend([base,base.parent])
    if alpha48 is not None:
        roots.extend([alpha48,alpha48.parent,alpha48.parent.parent])
    candidates=set()
    for root in roots:
        for folder in (root,root/'PortalRTX_Alpha50',
                       root/'PortalRTX_Alpha50_Coverage_Safe_Test'/'PortalRTX_Alpha50'):
            candidates.update((folder/'logs').glob('*/remix-dxvk.log'))
    criteria = ('renderer_sha256','mouse_helper_sha256','shader_sha256',
                'forecast_cap_cdeg','max_wake_us','adaptive_wake','ipc_cache','focus_grace_ms',
                'rotation_only','present_mode_override','gain_mode')
    for log in sorted(candidates, key=lambda p:p.parent.name, reverse=True):
        try:
            info = read_json(log.parent/'Launch-Alpha50.json')
            if info.get('mode') != 'alpha50_reserve25' or info.get('shader_sha256') != SHADER_SHA or info.get('forecast_lead_us') != 2600 or info.get('wake_lead_us') != 1400:
                continue
            if not all(info.get(k) == current[k] for k in criteria):
                continue
            with log.open(encoding='utf-8', errors='replace') as stream:
                prior = timing_lines(stream,'Alpha50 reference (2600/1400 us) '+log.parent.name)
            if len(prior)==3:
                return prior + ['Reference uses the identical shader and reserve; timing profile differs intentionally. Movement and GPU load are not matched.']
        except (OSError,ValueError,KeyError,TypeError):
            continue
    return []


def report(logdir, base=None, alpha48=None):
    log = logdir / 'remix-dxvk.log'
    if not log.is_file():
        say('No renderer log in this session. Check the game rtx-remix logs folder.')
        return
    lines = log.read_text(encoding='utf-8', errors='replace').splitlines()
    modes = [x.split('selected=')[1].split()[0] for x in lines if '[ALPHA33] PRESENT ' in x and 'selected=' in x]
    angles = [float(m.group(1)) for x in lines if '[ALPHA17] WARP ' in x
              for m in [re.search(r'angle_deg=([0-9.eE+-]+)',x)] if m]
    final = [s for s in lines if any(x in s for x in ('[ALPHA22] MODE','[ALPHA22] FINAL','[ALPHA25] MODE','[ALPHA25] FINAL','[ALPHA17] FINAL','[ALPHA05] FINAL','[ALPHA19] FINAL','[ALPHA34] FINAL','[ALPHA40] COMPOSE','[ALPHA41] RECOVER','[ALPHA41] FINAL','[ALPHA41] TARGET_REJECT','[ALPHA42] FIXED','[ALPHA42] FINAL','[ALPHA48] FINAL','[ALPHA48] MENU_GUARD','[ALPHA48] MENU_BYPASS','[ALPHA48] GAMEPLAY_CURSOR_HIDDEN'))]
    current = read_json(logdir / 'Launch-Alpha51.json')
    toggles = [x for x in lines if any(tag in x for tag in (
        '[ALPHA03] CONTINUOUS_', '[ALPHA03HUD] HUD_', '[ALPHA14HUD] HUD_ENABLED'))]
    summary = ['Alpha51 session   ' + current['mode'], f'Requested prediction {current["forecast_lead_us"]} us; wake floor {current["wake_lead_us"]} us', 'Present modes = ' + (', '.join(modes) or 'unknown'),
               'Logged warp samples = ' + str(len(angles)),
               'Largest sampled turn in degrees = ' + (str(max(angles)) if angles else 'unknown'),
               'A skipped warp can still present the original picture. Display scanout was not measured.']
    native_timing = [x for x in lines if '[ALPHA22] MODE' in x]
    if native_timing:
        match = re.search(r'predictive_lead_us=(\d+)\s+wake_lead_us=(\d+)',native_timing[-1])
        if match and tuple(map(int,match.groups())) == (current['forecast_lead_us'],current['wake_lead_us']):
            summary.append('Native timing configuration: MATCH')
        else:
            summary.append('WARNING: native timing differs from requested profile or is unreadable.')
    else:
        summary.append('WARNING: no native timing mode line found.')
    gain = gain_report(lines, current)
    timing = timing_lines(lines, 'Alpha51')
    try:
        if not current.get("identity_diagnostic", False):
            timing += previous_timings(current, base, alpha48)
    except (OSError, ValueError, KeyError):
        pass
    timing += ['GPU timings exclude display scanout. Compare similar turns with the same FG and quality settings.']
    summary += ['Effective shader scale = '+str(current['fixed_scale'])+'; native scale = 0.85. Native coverage counters use native scale.'] + gain + timing + final + ['Recorded warp and HUD controls'] + toggles
    (logdir / 'Summary-Alpha51.txt').write_text('\n'.join(summary)+'\n', encoding='utf-8')
    say('\n'.join(summary[:5] + gain + timing))
    if not angles:
        say('No sampled warp submission found. Check the log before comparing.')
    helper_log = logdir / 'MouseHelper.txt'
    if helper_log.is_file() and 'ALPHA25_MOUSE_HELPER=READY' not in helper_log.read_text(encoding='utf-8', errors='replace'):
        say('The mouse helper did not report READY. Check MouseHelper.txt.')
    if modes and any(x != 'VK_PRESENT_MODE_FIFO_KHR' for x in modes):
        say('The renderer selected a mode other than FIFO.')
    bundle = logdir.with_suffix('.zip')
    with zipfile.ZipFile(bundle, 'x', compression=zipfile.ZIP_DEFLATED) as z:
        for name in ['Launch-Alpha51.json','Summary-Alpha51.txt','MouseHelper.txt','remix-dxvk.log','bridge32.log','bridge64.log']:
            path = logdir / name
            if path.is_file():
                z.write(path, name)
    say('Local test logs saved to ' + str(bundle))


def launch(base, game, receipt, alpha48, reserve=25, identity=False, timing_profile="predict"):
    strict = False
    prediction,wake = TIMINGS[timing_profile]
    stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    logdir = HERE / 'logs' / stamp
    logdir.mkdir(parents=True)
    mapping = 'Local\\PortalRTXReflex2Alpha14-' + uuid.uuid4().hex
    env = environment(game, logdir, mapping)
    env['PORTALRTX_ALPHA22_PRED_US'] = str(prediction)
    env['PORTALRTX_ALPHA22_WAKE_US'] = str(wake)
    shader, shader_sha = IDENTITY if identity else PROFILES[reserve]
    env['PORTALRTX_ALPHA17_SPV'] = str(shader)
    env['PORTALRTX_ALPHA40_COMPOSE'] = '1'
    env['PORTALRTX_ALPHA41_RECOVER'] = '1'
    env['PORTALRTX_ALPHA42_FIXED'] = '1'
    env['PORTALRTX_ALPHA42_RESERVE'] = '15' # native identity copies; shader sets effective scale
    env['PORTALRTX_ALPHA42_STRICT'] = '1' if strict else '0'
    env['PORTALRTX_ALPHA48_MENU_GUARD'] = '1'
    fixed, reason = False, 'Preserving your Alpha42 automatic calibration'
    mode = 'alpha51_identity_test' if identity else 'alpha51_'+timing_profile+'_reserve'+str(reserve)
    record = dict(mode=mode, gain_mode='fixed' if fixed else 'auto', gain_reason=reason,
                  yaw_deg_per_count=YAW if fixed else None, pitch_deg_per_count=PITCH if fixed else None,
                  renderer_sha256=receipt['dll'],
                  mouse_helper_sha256=receipt['helper'], shader_sha256=shader_sha,
                  shader_file=shader.name, present_mode_override='FIFO', forecast_lead_us=prediction, timing_profile=timing_profile,
                  wake_lead_us=wake, forecast_cap_cdeg=85, max_wake_us=3500, adaptive_wake=True,
                  ipc_cache=True, focus_grace_ms=45, latency_hud=True, rotation_only=True, partial_projective_strength=not identity, identity_diagnostic=identity,
                  physical_latency_measured=False, target_recovery=True, alpha40_compose=True,
                  fixed_scale=1-reserve/100, reserve_percent=reserve, native_reserve_percent=15, native_coverage_scale=0.85, strict_coverage=strict, true_overscan=False, edge_mapping='identity_only' if identity else 'global_coverage_safe_homography', hud_residual_filter=True, menu_guard=True, start_warp_off=True)
    (logdir / 'Launch-Alpha51.json').write_text(json.dumps(record, indent=2)+'\n', encoding='utf-8')
    say(f'ALPHA51_LAUNCH {timing_profile} | FIFO | rotation | forecast {prediction} us | wake floor {wake} us')
    say('Shader ' + shader.name)
    say('IDENTITY DIAGNOSTIC: no rotational correction; native warp and crop still run.' if identity else 'Coverage-safe mode: full correction when covered; globally limit large corrections. No local edge fitting or scene crossfade.')
    say('ALPHA51_GAIN=' + ('FIXED yaw -0.066 pitch +0.066' if fixed else 'AUTO'))
    say(reason)
    say('Effective shader scale: '+str(1-reserve/100)+' | reserve: '+str(reserve)+'%')
    say('Native reserve = 15%; renderer coverage counters describe 0.85, not the effective shader crop.')
    if reserve:
        say('Reserve crop is applied to eligible unwarped pictures too. Menu, disabled Warp and unavailable batches use stock scale.')
        say('Reserve adds identity copies on some skipped warps. Check latency and GPU load.')
    if strict:
        say('Strict coverage limits large mouse corrections. Diagnostic only.')
    say('STARTUP: Warp OFF. Select New Game at normal FOV, then press F8 in gameplay to enable.')
    say('Visible cursor bypasses Warp automatically. For a software-cursor menu press F8 OFF manually.')
    say('Keep this window open until the game closes. Logs in ' + str(logdir))
    with (logdir / 'MouseHelper.txt').open('wb') as f:
        game_proc = subprocess.Popen([str(game / 'hl2.exe'), '-game', 'portal_rtx'], cwd=game, env=env)
        helper_proc = None
        try:
            helper_proc = subprocess.Popen([str(base / 'Alpha25Mouse.exe'), str(game_proc.pid), mapping],
                                           cwd=base, env=env, stdout=f, stderr=subprocess.STDOUT,
                                           creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
            rc = game_proc.wait()
        finally:
            if helper_proc and helper_proc.poll() is None:
                helper_proc.terminate()
                try:
                    helper_proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    helper_proc.kill()
                    helper_proc.wait()
    report(logdir, base, alpha48)
    if rc:
        raise RuntimeError('Portal RTX exited with code ' + str(rc))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', help='Your built PortalRTX_Alpha34 directory')
    parser.add_argument('--game', help='Your game directory with hl2.exe')
    parser.add_argument('--check', action='store_true', help='Verify files without launching')
    parser.add_argument('--alpha48', help='Installed Alpha48 folder containing Alpha48-install.json')
    parser.add_argument('--timing', choices=tuple(TIMINGS), default='predict')
    parser.add_argument('--identity-test', action='store_true', help='Diagnostic only: run warp path with identity mapping')
    parser.add_argument('--reserve', type=int, choices=(25,), default=25)
    args = parser.parse_args()
    if os.name != 'nt' and not args.check:
        raise RuntimeError('Game launch requires Windows.')
    base = choose_base(args.base)
    game = game_folder(base, args.game)
    say('ALPHA51_BASE=' + str(base))
    alpha48 = choose_alpha48(base, game, args.alpha48)
    receipt = validate_alpha48(base, game, alpha48)
    say('ALPHA51_CHECK=PASS  Alpha48 renderer, helper, camera modules and Alpha51 shader verified; no installation or build needed')
    if args.check:
        say('Gain check  AUTO  Preserving Alpha42 automatic calibration')
    if not args.check:
        require_game_closed()
        launch(base, game, receipt, alpha48, args.reserve, args.identity_test, args.timing)


if __name__ == '__main__':
    try:
        main()
    except (Exception, KeyboardInterrupt) as exc:
        say('ALPHA51_ERROR ' + str(exc))
        sys.exit(1)
