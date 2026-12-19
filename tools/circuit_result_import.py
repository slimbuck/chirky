"""Offline result-pose import, invoked by build-circuit-art.py only.

Sample generated source strips once onto Arthur's native grid. Shared scales
within each clip preserve the bow/sob motion; feet are registered by translation.
"""
import json
import hashlib
import numpy as np
from PIL import Image


def import_results(game, source, destination):
    recipe = json.loads((game / 'art/arthur/result-reduction.json').read_text())
    idle = Image.open(game / 'art/arthur/idle-approved.png').convert('RGBA').crop((0, 0, 96, 96))
    original = np.asarray(idle)
    palette = np.unique(original[original[:, :, 3] > 0, :3], axis=0)
    palette = np.vstack([palette, recipe['tear_colours']]).astype(np.uint8)
    pim = Image.new('P', (1, 1))
    pim.putpalette(palette.flatten().tolist()+palette[0].tolist()*(256-len(palette)))
    destination.mkdir(parents=True, exist_ok=True)
    cells = []
    details = {}
    for clip in recipe['clips']:
        path = source / (clip['id']+'.png')
        im = Image.open(path).convert('RGBA')
        assert list(im.size) == recipe['source_size']
        reference = np.asarray(Image.open(game / clip['reference']).convert('RGBA'))[:, :96]
        ry, rx = np.where(reference[74:80, :, 3] > 0)
        centre = (rx.min()+rx.max())/2
        width = rx.max()-rx.min()+1
        strip = np.asarray(im)
        panel_width = im.width//3
        first = strip[:, :panel_width]
        yy, xx = np.where(first[:, :, 3] >= 192)
        bottom = int(yy.max())
        foot_x = np.where(first[bottom-50:bottom+1, :, 3] >= 192)[1]
        sx = (foot_x.max()-foot_x.min()+1)/width
        sy = (bottom-int(yy.min())+1)/clip['native_height']
        sheet = Image.new('RGBA', (288, 96))
        planted = None
        frames = []
        for n in range(3):
            ar = strip[:, n*panel_width:(n+1)*panel_width]
            mask = ar[:, :, 3] >= 192
            bottom = int(np.where(mask)[0].max())
            foot_x = np.where(mask[bottom-50:bottom+1])[1]
            foot_centre = (foot_x.min()+foot_x.max())/2
            qi = np.asarray(Image.fromarray(ar[:, :, :3]).quantize(palette=pim, dither=Image.Dither.NONE))
            qi = np.where(qi < len(palette), qi, 0)
            native = np.zeros((96, 96, 4), np.uint8)
            for y in range(80):
                ya = max(0, round(bottom+1-(80-y)*sy))
                yb = min(im.height, round(bottom+1-(79-y)*sy))
                for x in range(1, 95):
                    xa = max(0, round(foot_centre+(x-centre-.5)*sx))
                    xb = min(panel_width, round(foot_centre+(x-centre+.5)*sx))
                    if yb<=ya or xb<=xa:
                        continue
                    m = mask[ya:yb, xa:xb]
                    if m.mean() < .43:
                        continue
                    yy, xx = np.mgrid[:yb-ya, :xb-xa]
                    weights = .5+np.exp(-((xx/(xb-xa)-.5)**2+(yy/(yb-ya)-.5)**2)/.13)
                    counts = np.bincount(qi[ya:yb, xa:xb][m], weights=weights[m], minlength=len(palette))
                    colour = ar[ya:yb, xa:xb, :3][m].mean(0)*.65+palette[counts.argmax()]*.35
                    native[y,x,:3] = palette[((palette.astype(float)-colour)**2).sum(1).argmin()]
                    native[y,x,3] = 255
            # Retain the generated first pose's planted lower legs throughout
            # the clip. No new body art or procedural geometry is introduced.
            if planted is None:
                planted = native[clip['planted_from_row']:].copy()
            else:
                native[clip['planted_from_row']:] = planted
            cell = Image.fromarray(native)
            cell.save(destination / f"{clip['id']}-{n}.png")
            sheet.paste(cell, (n*96, 0));cells.append(cell)
            feet = [cell.crop((x, 0, r, 96)).getbbox()[3]-1 for x,r in [(0,48),(48,96)]]
            frames.append({'bounds':cell.getbbox(), 'feet_rows':feet})
        sheet.save(destination / f"{clip['id']}-v1.png")
        details[clip['id']] = {'source_sha256':hashlib.sha256(path.read_bytes()).hexdigest(),
                              'source_pixels_per_texel':[float(sx),float(sy)],'frames':frames}
    (destination / 'import.json').write_text(json.dumps(details,indent=2)+'\n')
    review = Image.new('RGB', (384,192), '#293541')
    for row in range(2):
        for col, cell in enumerate([idle]+cells[row*3:row*3+3]):
            review.paste(cell,(col*96,row*96),cell)
    review.save(destination / 'review-1x.png')
    review.resize((1536,768),Image.Resampling.NEAREST).save(destination / 'review-4x.png')
