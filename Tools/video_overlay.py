# Surimpressions « preuve » : formes d'onde avant/après, chiffres mesurés, effets AI FX repérés
import sys, subprocess, numpy as np, soundfile as sf, pyloudnorm as pyln
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from scipy.signal import butter, sosfilt
F = '/home/claude/t2f-master-mix/Assets/fonts/'
def font(sz, w='SemiBold'): return ImageFont.truetype(F + f'Barlow-{w}.ttf', sz)
W, H, Y0 = 1080, 430, 1478           # zone en bas de la vidéo
FPS = 30
CYAN, PINK, GREY = (63, 224, 230), (255, 79, 196), (150, 158, 175)
FX = {0: ('BACKVERB', (63, 224, 230)), 1: ('REVERSE', (176, 108, 255)), 2: ('ÉCHO', (58, 168, 255)), 3: ('STUTTER', (255, 165, 58))}

def envelope(x, n):
    m = np.abs(x.mean(1)); k = len(m) // n
    return np.array([m[i*k:(i+1)*k].max() for i in range(n)])

def glow_text(img, xy, text, fnt, col, anchor='la', glow=6):
    lay = Image.new('RGBA', img.size, (0, 0, 0, 0)); d = ImageDraw.Draw(lay)
    d.text(xy, text, font=fnt, fill=col + (255,), anchor=anchor)
    g = lay.filter(ImageFilter.GaussianBlur(glow)); img.alpha_composite(g); img.alpha_composite(g); img.alpha_composite(lay)

LANE_BG = (22, 26, 36)
def lane(d, x0, y0, w, h, env, col, alpha, grad=None):
    n = len(env)
    k = alpha / 255.0
    for i, v in enumerate(env):
        x = x0 + i * w / n; a = min(1.0, v) * (h / 2 - 2)
        c = col
        if grad is not None:
            t = i / n; c = tuple(int(grad[0][j] * (1 - t) + grad[1][j] * t) for j in range(3))
        c = tuple(int(LANE_BG[j] * (1 - k) + c[j] * k) for j in range(3))   # couleur pré-mélangée, opaque
        d.rectangle([x, y0 + h / 2 - a, x + max(1, w / n - 1), y0 + h / 2 + a], fill=c + (255,))

def measured(a, b, sr):
    # uniquement des écarts réellement mesurés entre la voix brute et la voix traitée
    m = pyln.Meter(sr); out = []
    dv = m.integrated_loudness(b) - m.integrated_loudness(a)
    if dv >= 1: out.append(('VOLUME', dv))
    def band(z, f1, f2):
        Z = np.abs(np.fft.rfft(z.mean(1)))**2; f = np.fft.rfftfreq(len(z), 1/sr)
        return 10*np.log10(Z[(f >= f1) & (f < f2)].sum() / Z[(f >= 100) & (f < 16000)].sum())
    cand = [('PRÉSENCE', band(b, 2000, 5000) - band(a, 2000, 5000)), ('AIR', band(b, 8000, 16000) - band(a, 8000, 16000))]
    def gaps(z, ref):
        e = 20*np.log10(np.sqrt(np.convolve(z.mean(1)**2, np.ones(2400)/2400, 'same')) + 1e-9)
        er = 20*np.log10(np.sqrt(np.convolve(ref.mean(1)**2, np.ones(2400)/2400, 'same')) + 1e-9)
        g = er < np.percentile(er, 25); return np.mean(e[g]) - np.mean(e[~g])
    cand.append(('ESPACE', gaps(b, a) - gaps(a, a)))
    cand.sort(key=lambda c: -c[1])
    out += [c for c in cand if c[1] >= 1][:3 - len(out)]
    return [f'{n} +{v:.0f} dB' for n, v in out]

def stats(raw, pro, sr):
    m = pyln.Meter(sr)
    lr, lp = m.integrated_loudness(raw), m.integrated_loudness(pro)
    hp = butter(4, 4000, 'high', fs=sr, output='sos')
    hr = 10*np.log10(np.mean(sosfilt(hp, raw.mean(1))**2) / np.mean(raw.mean(1)**2))
    hpp = 10*np.log10(np.mean(sosfilt(hp, pro.mean(1))**2) / np.mean(pro.mean(1)**2))
    def crest(x):
        e = np.sqrt(np.convolve(x.mean(1)**2, np.ones(2400)/2400, 'same')); act = e > e.max() * 0.1
        return 20*np.log10(np.percentile(e[act], 98) / np.percentile(e[act], 30))
    return lp - lr, hpp - hr, crest(pro) - crest(raw)

def render(scene_wav, scene_mp4, out_mp4, kind, marks_file=None, labels=('VOIX BRUTE', 'AVEC T2F')):
    s, sr = sf.read(scene_wav); n = len(s); h = n // 2
    a, b = s[:h], s[h:2*h]
    N = 230; lx, lw = 220, 820
    ea, eb = envelope(a, N), envelope(b, N)
    mx = max(ea.max(), eb.max()); ea /= mx; eb /= mx
    marks = []
    if marks_file:
        for line in open(marks_file):
            t, p, q = map(int, line.split())
            if p < h: continue                      # seulement les effets de l'APRÈS
            p, q = p - h, min(q, 2*h) - h
            if q > p: marks.append((t, p, q))
    if kind == 'ab':
        chips = measured(a, b, sr)
    # fonds statiques : AVANT actif / APRÈS actif
    bases = []
    for active in (0, 1):
        img = Image.new('RGBA', (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        d.rounded_rectangle([18, 6, W - 18, H - 8], 26, fill=(13, 16, 23, 246), outline=CYAN + (170,), width=2)
        d.text((40, 24), 'LA PREUVE EN IMAGES', font=font(26, 'Bold'), fill=(235, 238, 245, 255))
        d.text((W - 40, 28), 'même phrase, jouée 2 fois', font=font(20, 'Medium'), fill=GREY + (255,), anchor='ra')
        for li, (env, lab) in enumerate(((ea, labels[0]), (eb, labels[1]))):
            y = 72 + li * 128; on = li == active
            col = GREY if li == 0 else PINK
            d.rounded_rectangle([34, y, W - 34, y + 112], 14, fill=(22, 26, 36, 255), outline=(col if on else (60, 66, 80)) + (255,), width=3 if on else 1)
            d.text((52, y + 40), lab, font=font(27, 'Bold'), fill=(col if on else (110, 116, 130)) + (255,))
            d.text((52, y + 74), 'ÉCOUTE' if on else '', font=font(18, 'Medium'), fill=(235, 238, 245, 200))
            if li == 0: lane(d, lx, y + 8, lw - 40, 96, env, GREY, 255 if on else 110)
            elif kind == 'ai':
                # la voix en gris + ce que l'IA a ajouté, en couleur
                lane(d, lx, y + 8, lw - 40, 96, ea, GREY, 150 if on else 80)
                fx = envelope(b - a, N) / mx
                n_ = len(fx)
                for i, v in enumerate(fx):
                    pos = i / n_ * h; col = PINK
                    for t_, p_, q_ in marks:
                        if p_ <= pos <= q_: col = FX[t_][1]
                    xx = lx + i * (lw - 40) / n_; aa = min(1.0, v * 1.6) * 46
                    k = 1.0 if on else 0.45
                    c = tuple(int(LANE_BG[j] * (1 - k) + col[j] * k) for j in range(3))
                    if aa > 1: d.rectangle([xx, y + 56 - aa, xx + 2, y + 56 + aa], fill=c + (255,))
            else: lane(d, lx, y + 8, lw - 40, 96, env, None, 255 if on else 110, grad=(CYAN, PINK))
        if kind == 'ai':
            y = 72 + 128
            lay = Image.new('RGBA', img.size, (0, 0, 0, 0)); dl = ImageDraw.Draw(lay)
            for t, p, q in marks:
                name, col = FX[t]
                x1 = lx + p / h * (lw - 40); x2 = min(lx + lw - 40, lx + q / h * (lw - 40))
                dl.rectangle([x1, y + 30, x2, y + 106], fill=col + (22,))
            img.alpha_composite(lay); d = ImageDraw.Draw(img)
            lastEnd = [-1, -1]
            for t, p, q in sorted(marks, key=lambda m: m[1]):
                name, col = FX[t]
                row = 1 if t == 0 else 0          # backverb en bas, les autres en haut
                x1 = lx + p / h * (lw - 40)
                tw = d.textlength(name, font=font(17, 'Bold'))
                if x1 > lastEnd[row] + 4 and x1 + tw < lx + lw - 30:
                    d.rectangle([x1, y + 6, x1 + 2, y + 106], fill=col + (255,))
                    d.text((x1 + 6, y + (8 if row == 0 else 84)), name, font=font(17, 'Bold'), fill=col + (255,))
                    lastEnd[row] = x1 + tw + 6
        bases.append(img)
    nf = int(round(n / sr * FPS))
    p = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-i', scene_mp4, '-f', 'rawvideo', '-pix_fmt', 'rgba', '-s', f'{W}x{H}', '-r', str(FPS), '-i', '-',
                          '-filter_complex', f'[0:v][1:v]overlay=0:{Y0}:shortest=1', '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '18', '-pix_fmt', 'yuv420p', '-r', str(FPS), out_mp4],
                         stdin=subprocess.PIPE)
    for fi in range(nf):
        t = fi / FPS; smp = int(t * sr); active = 0 if smp < h else 1
        img = bases[active].copy(); d = ImageDraw.Draw(img)
        ph = (smp % h) / h; x = lx + ph * (lw - 40); y = 72 + active * 128
        d.rectangle([x - 1.5, y + 4, x + 1.5, y + 108], fill=(255, 255, 255, 255))
        d.polygon([(x - 9, y - 2), (x + 9, y - 2), (x, y + 10)], fill=(255, 255, 255, 255))
        if kind == 'ab':
            if active == 1:   # les chiffres apparaissent pendant l'APRÈS
                cw = 1000 // max(1, len(chips))
                for ci, txt in enumerate(chips):
                    appear = min(1.0, max(0.0, (t - h / sr - 0.25 - ci * 0.35) / 0.3))
                    if appear <= 0: continue
                    cx = 40 + ci * cw
                    d.rounded_rectangle([cx, 340, cx + cw - 20, 404], 14, fill=(18, 22, 31, int(255 * appear)), outline=CYAN + (int(255 * appear),), width=2)
                    d.text((cx + (cw - 20) // 2, 372), txt, font=font(25, 'Bold'), fill=(235, 238, 245, int(255 * appear)), anchor='mm')
            else:
                d.text((W // 2, 372), 'Voix brute : sans plugin', font=font(26, 'Medium'), fill=GREY + (255,), anchor='mm')
        else:
            if active == 1:
                now = [m for m in marks if m[1] <= smp - h <= m[2]]
                if now:
                    name, col = FX[now[-1][0]]
                    glow_text(img, (W // 2, 372), name + ' !', font(44, 'Bold'), col, anchor='mm', glow=7)
                else:
                    d.text((W // 2, 372), "L'IA place les effets toute seule", font=font(26, 'Medium'), fill=(235, 238, 245, 255), anchor='mm')
            else:
                d.text((W // 2, 372), 'Sans AI FX : voix seule', font=font(26, 'Medium'), fill=GREY + (255,), anchor='mm')
        p.stdin.write(img.tobytes())
    p.stdin.close(); p.wait()

if __name__ == '__main__':
    d = sys.argv[1]
    render(f'{d}/scene_01.wav', f'{d}/scene_01.mp4', f'{d}/ov_01.mp4', 'ab')
    render(f'{d}/scene_02.wav', f'{d}/scene_02.mp4', f'{d}/ov_02.mp4', 'ab')
    render(f'{d}/scene_03.wav', f'{d}/scene_03.mp4', f'{d}/ov_03.mp4', 'ai', f'{d}/scene_03_marks.txt', labels=('SANS AI FX', 'AVEC AI FX'))
