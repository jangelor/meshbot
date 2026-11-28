#!/usr/bin/env python3
"""APRSPH MESH guide v2.3: additive, fail-closed HTML update."""
from pathlib import Path
import argparse, datetime, os, shutil, tempfile

MARKER = '<!-- APRSPH MESH NET SECTION v2.3 -->'
SECTION = '''    <!-- APRSPH MESH NET SECTION v2.3 -->
    <section class="section sm mesh-net-section" id="mesh-net" aria-labelledby="mesh-net-title">
      <div class="container">
        <div class="section-header"><span class="eyebrow dark"><span class="dot"></span> Community check-ins and gateway experiments</span><h2 id="mesh-net-title">APRSPH MESH Net</h2><p>Our public MeshCore net connects radio check-ins with an online log. It gives participants a place to practice, see which messages reached a listening gateway, and learn more about the network.</p></div>
        <div class="mesh-net-layout">
          <div class="mesh-net-panel">
            <h3>Join the daily rolling net</h3>
            <ol class="mesh-net-steps"><li>Add the public hashtag channel <strong>#net</strong> in your MeshCore app or supported device.</li><li>Send a short check-in using your usual station name or callsign. Any message received on #net counts toward the net; no website registration is required.</li><li>Visit the public log to see received messages and reception details. A missing entry does not necessarily mean your radio message failed to reach other participants.</li></ol>
            <p>The net day begins at <strong>0000 UTC (8 AM Philippine time)</strong>. Browse daily logs or monthly archives, search displayed callsigns or station names, sort messages, and choose your preferred display time zone and appearance. The net periods remain based on UTC.</p>
            <a class="btn btn-ink" href="/meshcore/net/">Open MESH Net <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><use href="#i-arrow"/></svg></a>
          </div>
          <div class="mesh-net-panel">
            <h3>From radio to the web</h3>
            <p>MeshBot is our experimental gateway firmware. A Heltec V4 running MeshBot can listen to the designated public channel and send received records to the APRSPH website over Wi-Fi and HTTPS, without a dedicated computer or phone at the gateway.</p>
            <div class="mesh-net-flow" aria-label="A radio message travels directly or through repeaters to a listening MeshBot gateway, then over the internet to the public net log">
              <div class="mesh-net-node"><svg fill="none" stroke-width="1.7" aria-hidden="true"><use href="#i-chat"/></svg><strong>#net message</strong><small>LoRa radio</small></div><span class="mesh-net-arrow" aria-hidden="true">→</span>
              <div class="mesh-net-node"><svg fill="none" stroke-width="1.7" aria-hidden="true"><use href="#i-tower"/></svg><strong>MeshBot</strong><small>Direct or via repeaters</small></div><span class="mesh-net-arrow" aria-hidden="true">→</span>
              <div class="mesh-net-node"><svg fill="none" stroke-width="1.7" aria-hidden="true"><use href="#i-out"/></svg><strong>Web log</strong><small>Wi-Fi / HTTPS</small></div>
            </div>
            <p>Gateways can buffer a limited number of records during Internet interruptions and upload them after connectivity returns. Multiple listeners can report the same message; the server keeps one message with separate reception reports.</p>
            <p>Radio messaging itself does not need the Internet. The online log depends on gateway reception, power, connectivity, and server availability.</p>
            <a class="quiet-link" href="https://github.com/jangelor/meshbot" target="_blank" rel="noopener noreferrer">Explore the MeshBot project <svg fill="none" stroke-width="1.8" aria-hidden="true"><use href="#i-out"/></svg></a>
          </div>
        </div>
        <div class="mesh-net-apps">
          <article class="use-card"><div class="icon-box"><svg fill="none" stroke-width="1.8" aria-hidden="true"><use href="#i-people"/></svg></div><h3>Community participation</h3><p>Make routine check-ins, discover other stations, and practice using the mesh before you need it.</p></article>
          <article class="use-card"><div class="icon-box"><svg fill="none" stroke-width="1.8" aria-hidden="true"><use href="#i-map"/></svg></div><h3>Network experiments</h3><p>Compare reported hop counts, repeater path hashes, and reception measurements across listeners. Signal strength and SNR describe reception at the gateway, not every link along a route.</p></article>
          <article class="use-card"><div class="icon-box"><svg fill="none" stroke-width="1.8" aria-hidden="true"><use href="#i-shield"/></svg></div><h3>Contingency and EmComm exercises</h3><p>Explore volunteer check-ins, non-sensitive situation reports, and field coordination when normal connectivity is disrupted. Dedicated incident dashboards and private reporting remain future possibilities.</p></article>
        </div>
        <div class="mesh-net-notice"><strong>Public channel, public log.</strong> Messages on #net and their reception metadata may be published and archived online. Display names and callsigns are self-reported, not authenticated identities. Do not post sensitive information, precise personal locations, medical details, or private incident reports. The gateway is configured for the designated public channel; private messages and private channels are not included in this public log. This is an experimental supplementary communications service, not a monitored emergency dispatch service or a guarantee of delivery.</div>
      </div>
    </section>
'''
CSS = '''
    /* APRSPH MESH Net section v2.3 */
    .mesh-net-section { background: var(--cream); border-block: 1px solid var(--line); }
    .mesh-net-layout { display: grid; grid-template-columns: 1fr 1fr; gap: 18px; align-items: stretch; }
    .mesh-net-panel { min-width: 0; padding: 26px; border: 1px solid var(--line); border-radius: 18px; background: var(--paper); }
    .mesh-net-panel h3 { font-size: 21px; margin: 0 0 12px; }
    .mesh-net-panel p, .mesh-net-steps { color: var(--ink-soft); font-size: 14px; line-height: 1.73; }
    .mesh-net-steps { padding-left: 22px; }
    .mesh-net-steps li { padding-left: 4px; margin: 0 0 10px; }
    .mesh-net-panel .btn { margin-top: 6px; }
    .mesh-net-flow { display: grid; grid-template-columns: minmax(0,1fr) auto minmax(0,1fr) auto minmax(0,1fr); gap: 8px; align-items: center; margin: 20px 0; }
    .mesh-net-node { min-width: 0; border: 1px solid var(--line); background: var(--cream); border-radius: 12px; padding: 12px 6px; text-align: center; overflow-wrap: anywhere; }
    .mesh-net-node svg { display:block; width:24px; height:24px; stroke:#277c5d; margin:0 auto 8px; }
    .mesh-net-node strong, .mesh-net-node small { display:block; font-size: 12px; }
    .mesh-net-node small { font-size: 10px; margin-top: 4px; color: var(--ink-soft); }
    .mesh-net-arrow { color: #277c5d; font-size: 18px; }
    .mesh-net-apps { display:grid; grid-template-columns: repeat(3,minmax(0,1fr)); gap:15px; margin-top:18px; }
    .mesh-net-apps .use-card { min-height: 0; }
    .mesh-net-notice { margin-top:18px; padding:18px 20px; font-size:13px; line-height:1.7; border:1px solid var(--line); border-left:4px solid #277c5d; background:var(--paper); border-radius:10px; }
    html:not([data-theme="forest"]) .mesh-net-section { background:var(--ui-page); border-color:var(--ui-border); }
    html:not([data-theme="forest"]) .mesh-net-panel, html:not([data-theme="forest"]) .mesh-net-notice { background:var(--ui-panel); border-color:var(--ui-border); }
    html:not([data-theme="forest"]) .mesh-net-node { background:var(--ui-panel-alt); border-color:var(--ui-border); }
    html:not([data-theme="forest"]) .mesh-net-node svg, html:not([data-theme="forest"]) .mesh-net-arrow { color:var(--ui-accent); stroke:var(--ui-icon); }
    html:not([data-theme="forest"]) .mesh-net-notice { border-left-color:var(--ui-accent); }
    @media(min-width:781px) { .site-header .inner { gap:18px; } .nav { gap:14px; flex-wrap:wrap; justify-content:flex-end; padding-block:8px; } }
    @media(max-width:780px) { .mesh-net-layout, .mesh-net-apps { grid-template-columns:1fr; } .mesh-net-panel {padding:20px;} }
    @media(max-width:360px) { .mesh-net-flow { gap:4px; } .mesh-net-node { padding:10px 3px; } }
'''

def replace_one(s, old, new):
    if s.count(old)!=1: raise ValueError('Expected exactly one anchor: '+old[:100])
    return s.replace(old,new,1)

def update(s):
    if MARKER in s: raise ValueError('MESH Net section already installed; no changes made.')
    # Do not overwrite other content; require known unique insertion points.
    s=replace_one(s,'  </style>',CSS+'\n  </style>')
    s=replace_one(s,'          <a href="#who">Use cases</a>','          <a href="#who">Use cases</a>\n          <a href="#mesh-net">MESH Net</a>')
    s=replace_one(s,'        <p class="hero-note">','        <p class="hero-note"><a href="/meshcore/net/">Explore the public MESH Net log</a> · Daily rolling check-ins on #net.</p>\n        <p class="hero-note">')
    s=replace_one(s,'    <section class="section sm uses" id="who">',SECTION+'    <section class="section sm uses" id="who">')
    s=replace_one(s,'          <details><summary>Is MeshCore part of amateur radio?</summary>','          <details><summary>Does MESH Net log private messages?</summary><p>No. This public logger is configured for #net, a public hashtag channel. Messages and reception metadata on #net can appear online. Do not share confidential information there.</p></details>\n          <details><summary>Does MeshCore need a gateway to work?</summary><p>No. Radios communicate directly or through repeaters without Internet access. MeshBot adds an optional Internet log for designated public messages. A gateway outage does not by itself stop radio-to-radio messaging.</p></details>\n          <details><summary>Is MeshCore part of amateur radio?</summary>')
    s=replace_one(s,'          <a class="resource" href="https://aprsph.net/"','          <a class="resource" href="/meshcore/net/"><span><strong>APRSPH MESH Net</strong><small>Public MeshCore check-ins, reception reports and archives</small></span><svg fill="none" stroke-width="1.8"><use href="#i-out"/></svg></a>\n          <a class="resource" href="https://aprsph.net/"')
    s=replace_one(s,'          <a class="resource" href="https://github.com/jangelor/faketec-meshcore-ui"','          <a class="resource" href="https://github.com/jangelor/meshbot" target="_blank" rel="noopener noreferrer"><span><strong>MeshBot project</strong><small>Experimental MeshCore bot and public-channel gateway firmware</small></span><svg fill="none" stroke-width="1.8"><use href="#i-out"/></svg></a>\n          <a class="resource" href="https://github.com/jangelor/faketec-meshcore-ui"')
    s=replace_one(s,'<div class="footer-links"><a href="#join">','<div class="footer-links"><a href="/meshcore/net/">MESH Net</a><a href="#join">')
    s=s.replace('Guide v2.2','Guide v2.3 · MESH Net added 28 November 2026',1)
    s=s.replace('Practical off-grid messaging for families, neighbors, and the Philippine MeshCore community.','Practical off-grid messaging, community repeaters, MeshBot gateway experiments and the public MESH Net log for the Philippine MeshCore community.',1)
    return s

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('index',type=Path); p.add_argument('--output',type=Path,help='Write a separate preview; leave original intact'); p.add_argument('--apply',action='store_true',help='Back up and atomically replace the supplied index.html'); p.add_argument('--backup-dir',type=Path,default=Path('/var/backups/aprsph-mesh')); args=p.parse_args()
    if bool(args.output)==bool(args.apply): p.error('Choose exactly one of --output or --apply')
    source=args.index.resolve(strict=True); s=source.read_text(encoding='utf-8'); updated=update(s)
    if args.output:
        dest=args.output
        if dest.resolve()==source: p.error('Preview cannot overwrite original')
        dest.write_text(updated,encoding='utf-8'); print('Preview:',dest); return
    args.backup_dir.mkdir(parents=True,exist_ok=True); backup=args.backup_dir / ('meshcore-'+source.name+'.before-mesh-net-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')); shutil.copy2(source,backup)
    fd,tmp=tempfile.mkstemp(prefix='.mesh-guide-',dir=source.parent)
    try:
        with os.fdopen(fd,'w',encoding='utf-8') as f: f.write(updated); f.flush(); os.fsync(f.fileno())
        st=source.stat(); os.chmod(tmp,st.st_mode & 0o7777)
        if os.geteuid()==0: os.chown(tmp,st.st_uid,st.st_gid)
        if source.read_text(encoding='utf-8')!=s: raise RuntimeError('Source changed during update; not replaced')
        os.replace(tmp,source)
    finally:
        if os.path.exists(tmp): os.unlink(tmp)
    print('Updated:',source,'\nBackup:',backup)
if __name__=='__main__':
    try: main()
    except (ValueError,OSError,RuntimeError) as e: raise SystemExit('STOP: '+str(e))
