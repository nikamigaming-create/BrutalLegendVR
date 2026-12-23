"""Summarize native frame timings; nested stage columns are inclusive."""
import argparse,csv,gzip,json,math,statistics
from pathlib import Path

def summarize(path,mode=None,tail=None,activity=None,refresh_hz=90,warmup=0):
    if not math.isfinite(refresh_hz) or refresh_hz<=0:raise ValueError('refresh_hz must be positive')
    opener=gzip.open if str(path).endswith('.gz') else open
    with opener(path,'rt',newline='') as stream:rows=list(csv.DictReader(stream))
    rows=[r for r in rows if all(v is not None for v in r.values())]
    # A truncated final row is expected when inspecting a live buffered file.
    rejected=0;valid=[]
    for ordinal,row in enumerate(rows):
        try:
            values=[float(v) for k,v in row.items() if k.endswith('_ms') or k=='qpc_s']
            if not all(math.isfinite(v) and v>=0 for v in values) or float(row['frame_ms'])<=0:raise ValueError()
            for field in ('frame','transaction','mode','draws','activity'):
                if int(row.get(field,0))<0:raise ValueError()
            row['_ordinal']=ordinal
            valid.append(row)
        except (TypeError,ValueError):rejected+=1
    rows=valid
    if warmup and rows:
        start=float(rows[0]['qpc_s']);rows=[r for r in rows if float(r['qpc_s'])>=start+warmup]
    if mode is not None:rows=[r for r in rows if int(r['mode'])==mode]
    if activity is not None:rows=[r for r in rows if int(r.get('activity',0))==activity]
    if tail and rows:
        end=float(rows[-1]['qpc_s']);rows=[r for r in rows if float(r['qpc_s'])>=end-tail]
    if not rows:return dict(file=str(path),samples=0,rejected_rows=rejected,activity=activity,accepted=False,reason='No valid matching samples')
    def stats(values):
        v=sorted(values)
        return {k:round(x,3) for k,x in dict(mean=statistics.mean(v),p50=v[len(v)//2],
            p95=v[min(len(v)-1,int(len(v)*.95))],p99=v[min(len(v)-1,int(len(v)*.99))],max=max(v)).items()}
    metrics={k:stats([float(r[k]) for r in rows]) for k in rows[0] if k.endswith('_ms')}
    elapsed=sum(float(r['frame_ms']) for r in rows)/1000
    transactions=len({r['transaction'] for r in rows if int(r['transaction'])>0})
    budget=1000/refresh_hz
    overruns=sum(float(r['frame_ms'])>budget*1.05 for r in rows)
    consecutive=longest=0
    previous=None;previous_transaction=None;since_fresh=0;fresh_intervals=[];repeat_frames=0;longest_repeat=0
    for row in rows:
        contiguous=previous is not None and row['_ordinal']==previous['_ordinal']+1
        if not contiguous:
            consecutive=0;previous_transaction=None;since_fresh=0
        consecutive=consecutive+1 if float(row['frame_ms'])>budget*1.05 else 0
        longest=max(longest,consecutive)
        transaction=int(row['transaction'])
        if previous_transaction is not None:
            since_fresh+=float(row['frame_ms'])
            if transaction>0 and transaction!=previous_transaction:
                fresh_intervals.append(since_fresh);since_fresh=0
            elif transaction==previous_transaction:
                repeat_frames+=1;longest_repeat=max(longest_repeat,since_fresh)
        previous_transaction=transaction if transaction>0 else None
        previous=row
    activities={name:sum(int(r.get('activity',0))==value for r in rows)
                for value,name in ((0,'unknown'),(1,'on_foot'),(2,'driving'))}
    return dict(file=str(path),samples=len(rows),seconds=round(elapsed,3),fps=round(len(rows)/elapsed,2),
        rejected_rows=rejected,activity=activity,activity_samples=activities,refresh_hz=refresh_hz,
        budget_ms=round(budget,3),over_budget_tolerance_percent=5,
        over_budget_frames=overruns,over_budget_percent=round(100*overruns/len(rows),3),
        longest_over_budget_run=longest,
        fresh_frame_interval_ms=stats(fresh_intervals) if fresh_intervals else None,
        repeated_transaction_frames=repeat_frames,longest_repeat_ms=round(longest_repeat,3),
        acceptance_note='Timing summary only; scene coverage, runtime cadence and headset acceptance are separate gates',
        new_game_frames=transactions,new_game_fps=round(transactions/elapsed,2),
        mean_draws=round(statistics.mean(int(r['draws']) for r in rows),1),metrics=metrics)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('files',nargs='+',type=Path)
    p.add_argument('--mode',type=int);p.add_argument('--tail',type=float);p.add_argument('--out',type=Path)
    p.add_argument('--activity',type=int,choices=(0,1,2),help='0 unknown, 1 on foot, 2 driving (rendered rig)')
    p.add_argument('--refresh-hz',type=float,default=90);p.add_argument('--warmup',type=float,default=0)
    args=p.parse_args();result=[summarize(f,args.mode,args.tail,args.activity,args.refresh_hz,args.warmup) for f in args.files]
    output=json.dumps(result,indent=2)
    if args.out:args.out.write_text(output)
    print(output)
