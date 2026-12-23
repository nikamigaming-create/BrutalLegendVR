"""Frame-by-frame attribution from a bounded native gameplay proof window.

GPU timestamp spans overlap CPU wall times. Never add the two timelines.
"""
import argparse
import csv
import json
import math
import statistics
from collections import Counter
from pathlib import Path


def read_csv(path):
    with path.open(newline='') as stream:
        return [row for row in csv.DictReader(stream) if None not in row.values()]


def stats(values):
    values=sorted(values)
    if not values:return None
    return dict(mean=statistics.mean(values),median=values[len(values)//2],
                p95=values[min(len(values)-1,int(len(values)*.95))],
                p99=values[min(len(values)-1,int(len(values)*.99))],maximum=max(values))


def attributed(row):
    render=float(row['left_render_ms'])+float(row['right_render_ms'])
    readback=float(row['readback_ms']);copy=float(row['convert_ms']);ui=float(row['native_ui_ms'])
    gpu=float(row.get('gpu_transfer_ms',0));pacing=float(row.get('pacing_ms',0))
    if 'readback_unlock_ms' in row:
        readback+=float(row['readback_unlock_ms'])
        copy=float(row['eye_copy_ms'])+float(row['eye_tonemap_ms'])
    return dict(render_calls_ms=render,readback_wait_ms=readback,eye_copy_ms=copy,gpu_transfer_ms=gpu,native_ui_ms=ui,pacing_ms=pacing,
                other_ms=float(row['frame_ms'])-render-readback-copy-gpu-ui-pacing)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run',type=Path);parser.add_argument('--out',type=Path)
    parser.add_argument('--window',default='driving-window.json')
    parser.add_argument('--label',default='native Deuce driving fixture')
    args=parser.parse_args();run=args.run;out=args.out or run/'frame-analysis';out.mkdir(parents=True,exist_ok=True)
    window=json.loads((run/args.window).read_text());start,end=window['start'],window['end']
    rows={role:[r for r in read_csv(next(run.glob(f'blvr-{role}-perf-*.csv')))
                if start<float(r['qpc_s'])<end and float(r['frame_ms'])>0] for role in ('game','host')}
    capture_intervals=[]
    capture_intervals_known='captures' in window or args.window=='driving-window.json'
    if 'captures' in window:
        for capture in window['captures']:
            a,b=float(capture['start']),float(capture['end'])
            if not(math.isfinite(a) and math.isfinite(b) and start<=a<=b<=end):
                raise ValueError('Capture interval lies outside the measured window')
            capture_intervals.append((a,b))
    elif args.window=='driving-window.json':
        for i in (15,75):
            if len(window['samples'])>i+1:
                capture_intervals.append((window['samples'][i]['qpc_s'],window['samples'][i+1]['qpc_s']))
    gpu={}
    for r in read_csv(next(run.glob('blvr-game-gpu-*.csv'))):
        gpu.setdefault(int(r['frame']),{})[int(r['stage'])]=float(r['gpu_elapsed_ms'])
    explicit=all('transport_transaction' in r and 'producer_epoch' in r for r in rows['game']+rows['host'])
    host_counts=Counter((r.get('producer_epoch'),r.get('transport_transaction')) for r in rows['host']) if explicit else {}
    enriched=[]
    for r in rows['game']:
        qpc=float(r['qpc_s']);source=int(r.get('source_frame',r['transaction']));spans=gpu.get(source,{})
        values=attributed(r)
        enriched.append(dict(frame=int(r['frame']),source_frame=source,
            transport_transaction=int(r['transport_transaction']) if explicit else '',
            producer_epoch=r.get('producer_epoch',''),seconds=qpc-start,qpc_s=qpc,frame_ms=float(r['frame_ms']),
            budget_overrun_ms=max(0,float(r['frame_ms'])-1000/90),non_pacing_wall_ms=float(r['frame_ms'])-values['pacing_ms'],draws=int(r['draws']),**values,
            gpu_left_span_ms=spans.get(0,''),gpu_right_span_ms=spans.get(1,''),
            gpu_pair_span_ms=sum(spans.values()) if set(spans)=={0,1} else '',
            host_submissions_in_window=host_counts.get((r.get('producer_epoch'),r.get('transport_transaction')),0) if explicit else '',
            overlaps_capture=any(qpc-float(r['frame_ms'])/1000<b and qpc>a for a,b in capture_intervals) if capture_intervals_known else ''))
    with (out/'game-frames.csv').open('w',newline='') as stream:
        writer=csv.DictWriter(stream,fieldnames=enriched[0]);writer.writeheader();writer.writerows(enriched)
    with (out/'host-frames.csv').open('w',newline='') as stream:
        writer=csv.DictWriter(stream,fieldnames=rows['host'][0]);writer.writeheader();writer.writerows(rows['host'])
    fresh=[];previous=None;last_fresh=None;repeated=0
    for r in rows['host']:
        identity=(r.get('producer_epoch',''),r.get('transport_transaction',r['transaction']))
        if identity!=previous:
            if last_fresh is not None:fresh.append((float(r['qpc_s'])-start,(float(r['qpc_s'])-last_fresh)*1000))
            last_fresh=float(r['qpc_s'])
        else:repeated+=1
        previous=identity
    summary=dict(run=str(run.resolve()),seconds=end-start,game_samples=len(enriched),host_samples=len(rows['host']),
        game_frame_ms=stats([r['frame_ms'] for r in enriched]),
        non_pacing_wall_ms=stats([r['non_pacing_wall_ms'] for r in enriched]),
        fresh_game_interval_ms=stats([v for t,v in fresh]),host_repeated_frames=repeated,
        host_repeat_percent=repeated/len(rows['host'])*100,explicit_cross_process_identity=explicit,
        components={k:stats([r[k] for r in enriched]) for k in attributed(rows['game'][0])},
        gpu_pair_span_ms=stats([r['gpu_pair_span_ms'] for r in enriched if r['gpu_pair_span_ms']!='']),
        negative_residual_frames=sum(r['other_ms']<-.01 for r in enriched),
        capture_intervals_known=capture_intervals_known,
        game_without_capture_ms=stats([r['frame_ms'] for r in enriched if not r['overlaps_capture']]) if capture_intervals_known else None,
        worst_frames=sorted(enriched,key=lambda r:r['frame_ms'],reverse=True)[:10])
    if explicit:
        game_index={(r['producer_epoch'],r['transport_transaction']):r for r in rows['game']}
        joins=[(r,game_index[(r['producer_epoch'],r['transport_transaction'])]) for r in rows['host']
               if (r['producer_epoch'],r['transport_transaction']) in game_index]
        summary['matched_host_submissions']=len(joins)
        summary['source_mismatches']=sum(a['source_frame']!=b['source_frame'] for a,b in joins)
    for role in ('game','host'):
        elapsed=sum(float(r['frame_ms']) for r in rows[role])/1000
        summary[role+'_fps']=len(rows[role])/elapsed
        summary[role+'_fresh_fps']=len({(r.get('producer_epoch',''),r['transaction']) for r in rows[role] if int(r['transaction'])})/elapsed
    (out/'summary.json').write_text(json.dumps(summary,indent=2))
    labels={'render_calls_ms':'CPU-side eye render calls','readback_wait_ms':'GPU readback / lock waits',
            'eye_copy_ms':'Eye pixel copying / conversion','gpu_transfer_ms':'Direct GPU transfer submission',
            'native_ui_ms':'Native UI capture','pacing_ms':'Waiting for VR cadence','other_ms':'Other native / unattributed work'}
    lines=['# Native VR frame budget',f'\nSource: `{run.name}`. {len(enriched):,} game frames across {end-start:.2f} seconds of {args.label}.',
        '\n90 Hz budget: **11.11 ms**. These are measured wall-clock intervals, not estimates.',
        f"\nGame: **{summary['game_fps']:.2f} FPS**. Host: **{summary['host_fps']:.2f} FPS**, displaying **{summary['host_fresh_fps']:.2f} fresh game images/s**.",
        f"\nGame frame p95 / p99 / worst: **{summary['game_frame_ms']['p95']:.2f} / {summary['game_frame_ms']['p99']:.2f} / {summary['game_frame_ms']['maximum']:.2f} ms**.",
        '\n| Game-frame cost | Mean ms | p95 ms |','| --- | ---: | ---: |']
    for key,label in labels.items():
        s=summary['components'][key];lines.append(f"| {label} | {s['mean']:.3f} | {s['p95']:.3f} |")
    lines+=['\nComponent p95 values describe different frames and must not be summed. Pacing is intentional waiting, not rendering work. The residual includes native work outside the named scopes and scheduling; it is not a measured simulation cost.',
        f"\nExcluding explicit cadence waiting, game wall time p95 / p99 / worst is **{summary['non_pacing_wall_ms']['p95']:.2f} / {summary['non_pacing_wall_ms']['p99']:.2f} / {summary['non_pacing_wall_ms']['maximum']:.2f} ms**. This still includes driver/scheduler waits; it is not thread CPU time or proof of a display deadline.",
        f"\nGPU timestamp spans across both eye renders average **{summary['gpu_pair_span_ms']['mean']:.2f} ms**, p95 **{summary['gpu_pair_span_ms']['p95']:.2f} ms**. They overlap CPU render/readback times and are not GPU utilization counters.",
        f"\nThe host repeats an image on **{repeated:,} of {len(rows['host']):,} frames ({summary['host_repeat_percent']:.2f}%)**. Fresh-image interval p95 is **{summary['fresh_game_interval_ms']['p95']:.2f} ms**.",
        '\n| Slow game frame | Time in run, s | Total ms | Render calls | Readback | Copy | GPU submission | UI | Pacing | Other | Capture overlap |',
        '| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |']
    for r in summary['worst_frames'][:6]:
        lines.append(f"| {r['frame']} | {r['seconds']:.3f} | {r['frame_ms']:.3f} | {r['render_calls_ms']:.3f} | {r['readback_wait_ms']:.3f} | {r['eye_copy_ms']:.3f} | {r['gpu_transfer_ms']:.3f} | {r['native_ui_ms']:.3f} | {r['pacing_ms']:.3f} | {r['other_ms']:.3f} | {r['overlaps_capture']} |")
    lines+=['\nGPU transfer submission measures CPU wall time spent issuing transfers, not their GPU execution time. New traces split eye unlock from copying and subdivide native UI capture; those UI children are included in the UI total.',
        (f"\nCapture requests are flagged in the CSV; excluding those intervals gives game mean **{summary['game_without_capture_ms']['mean']:.3f} ms**, p95 **{summary['game_without_capture_ms']['p95']:.3f} ms**." if capture_intervals_known else '\nCapture intervals were not recorded for this window. Capture-overlap cells are blank; no capture-excluded timing is claimed.'),
        '\nThe legacy game `transaction` column contains a source-frame counter; the legacy host column contains a transport transaction. They cannot be directly joined. New traces include explicit source_frame, transport_transaction and producer_epoch fields. No end-to-end latency is inferred from the legacy IDs.',
        '\nThread CPU accounting is quantized at about 15.625 ms in these traces and is unsuitable for individual-frame CPU utilization. Stage timings are inclusive where nested. Host upload is inside bridge time; GPU spans, render/capture totals and their children must not be added together.',
        f"\nNegative attribution residuals: {summary['negative_residual_frames']}. This is a bounded simulator sample, not whole-game or physical-headset acceptance."]
    if explicit:
        lines.append(f"\nExact identity joins: **{summary['matched_host_submissions']:,} host submissions**, **{summary['source_mismatches']} source mismatches**. Counts are bounded by this window; a boundary frame can be unmatched. These IDs prove image identity, not input-to-photon latency.")
    (out/'report.md').write_text('\n'.join(lines))
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    fig,axes=plt.subplots(3,1,figsize=(12,10),layout='constrained')
    axes[0].plot([r['seconds'] for r in enriched],[r['frame_ms'] for r in enriched],lw=.6,color='#23689b',label='Game frame')
    axes[0].set_title(f'{args.label}: {len(enriched):,} individual game frames');axes[0].set_ylabel('Frame interval (ms)')
    axes[1].plot([t for t,v in fresh],[v for t,v in fresh],lw=.6,color='#ad5531',label='Fresh headset image')
    axes[1].set_title('Time between fresh game images submitted by the host');axes[1].set_ylabel('Fresh-image interval (ms)')
    for ax in axes[:2]:
        ax.axhline(1000/90,color='#a61c2c',ls='--',lw=1,label='90 Hz: 11.11 ms');ax.set_xlabel('Elapsed time (s)');ax.grid(alpha=.2);ax.legend(loc='upper right')
        for a,b in capture_intervals:ax.axvspan(a-start,b-start,color='grey',alpha=.15)
    colors=['#23689b','#e49444','#418b72','#bd6c43','#9a66a0','#bdd6df','#8b8b8b'];worst=summary['worst_frames'][:6];bottom=[0.]*len(worst)
    for (key,label),color in zip(labels.items(),colors):
        values=[r[key] for r in worst];axes[2].bar([str(r['frame']) for r in worst],values,bottom=bottom,label=label,color=color)
        bottom=[a+b for a,b in zip(bottom,values)]
    axes[2].axhline(1000/90,color='#a61c2c',ls='--',lw=1);axes[2].set_title('Where the six slowest frames spent their wall time')
    axes[2].set_xlabel('Native Present frame ID');axes[2].set_ylabel('Time (ms)');axes[2].legend(fontsize=8,ncol=2);axes[2].grid(axis='y',alpha=.2)
    fig.savefig(out/'frame-budget.png',dpi=150);fig.savefig(out/'frame-budget.svg');plt.close(fig)
    print(json.dumps({k:v for k,v in summary.items() if k not in ('worst_frames','components')},indent=2))


if __name__=='__main__':main()
