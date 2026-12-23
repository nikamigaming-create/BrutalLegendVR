"""Build a small local Eddie soundboard from the user's installed game.

No audio or subtitle text is distributed. vgmstream-cli decodes the original
FSB bank; the owned AudioWavebankData resource supplies the subsong identities
(FSB basic headers repeat the first name, so CLI names alone are insufficient).
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import wave

from import_eddie_assets import resources, extract

CODES = ('HFIN021ROAD', 'HMFB006ROAD', 'CASC016ROAD', 'OWAI014ROAD',
         'OWSS011ROAD', 'AAMS003ROAD', 'AADS003ROAD', 'HMRH007ROAD')


def import_sayings(game, output, decoder):
    game, output, decoder = Path(game), Path(output), Path(decoder)
    bank = game / 'Win/Audio/BrutalLegend_USEnglish/USEnglish_Streaming.fsb'
    if not bank.is_file() or not decoder.is_file():
        raise ValueError('Owned English bank and vgmstream-cli executable are required')
    wanted = {'audio/soundbanks/brutallegend_usenglish/usenglish_streaming_win': None,
              'stringtable/brutallegend_usenglish': None}
    for header in sorted((game / 'Win/Packs').glob('*.~h')):
        for entry in resources(header):
            if entry['name'] in wanted:
                wanted[entry['name']] = extract(entry)
    if any(value is None for value in wanted.values()):
        raise ValueError('Owned voice index/subtitles are missing')
    index, strings = wanted.values()
    names = re.search(rb'WavNames=\[([^]]+)\]', index)[1].decode('ascii').split(',')
    lengths = [float(v) for v in re.search(rb'WavLengths=\[([^]]+)\]', index)[1].split(b',')]
    if len(names) != len(lengths) or len(names) != len(set(names)):
        raise ValueError('Voice index is ambiguous')
    output.mkdir(parents=True, exist_ok=True)
    lines, receipts = ['BLVR_SAYINGS_V1'], []
    for code in CODES:
        number = names.index(code) + 1
        match = re.search(code.encode() + rb'=LineCodeData\{Text=("(?:\\.|[^"\\])*"|[^;]*);', strings)
        if not match:
            raise ValueError('Missing subtitle: ' + code)
        label = match[1].decode('utf-8').strip('"').strip()
        if any(c in label for c in '\t\r\n') or len(label) > 160:
            raise ValueError('Unsupported subtitle layout: ' + code)
        meta = json.loads(subprocess.check_output([str(decoder), '-m', '-I', '-s', str(number), str(bank)], text=True))
        duration = meta['numberOfSamples'] / meta['sampleRate']
        if meta['streamInfo']['total'] != len(names) or not .1 < duration < 12 or abs(duration-lengths[number-1]) > .15:
            raise ValueError('Voice bank and owned index disagree: ' + code)
        target = output / (code + '.wav')
        subprocess.run([str(decoder), '-i', '-W', '1', '-s', str(number), '-o', str(target), str(bank)],
                       check=True, capture_output=True, timeout=30)
        with wave.open(str(target)) as audio:
            if audio.getsampwidth() != 2 or audio.getnchannels() not in (1, 2) or audio.getnframes() <= 0:
                raise ValueError('Invalid decoded voice: ' + code)
        lines.append(f'{code}\t{label}\t{target.name}')
        receipts.append(dict(code=code, subsong=number, seconds=duration,
                             sha256=hashlib.sha256(target.read_bytes()).hexdigest()))
    # Publish the complete catalog last; a failed import cannot expose half a wheel.
    temporary = output / 'sayings.tsv.tmp'
    temporary.write_text('\n'.join(lines)+'\n', encoding='utf-8')
    temporary.replace(output / 'sayings.tsv')
    (output / 'provenance.json').write_text(json.dumps(dict(
        source=str(bank), decoder_sha256=hashlib.sha256(decoder.read_bytes()).hexdigest(),
        index_sha256=hashlib.sha256(index).hexdigest(), clips=receipts), indent=2))
    return receipts


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=Path)
    parser.add_argument('--output', type=Path, default=Path('assets/sayings'))
    parser.add_argument('--decoder', type=Path, required=True)
    args = parser.parse_args()
    print(json.dumps(import_sayings(args.game, args.output, args.decoder), indent=2))
