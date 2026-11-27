#!/usr/bin/env python3
"""Local-only relay flag from the existing custom-companion-relay-cli design."""
from pathlib import Path
import sys
root=Path(sys.argv[1]); folder=root/'examples/companion_radio'
hp=folder/'MyMesh.h'; cp=folder/'MyMesh.cpp'; h=hp.read_text(); c=cp.read_text()
def once(s,a,b):
    if s.count(a)!=1: raise RuntimeError('Unexpected relay anchor: '+a)
    return s.replace(a,b,1)
if 'CUSTOM_RELAY_CLI_V1' in c: sys.exit(0)
if '_ad_hoc_relay_enabled' not in h:
    a='  void setBLEPin(uint32_t active_pin);'
    h=once(h,a,a+'''\n  bool isAdHocRelayEnabled() const { return _ad_hoc_relay_enabled; }
  void setAdHocRelayEnabled(bool enabled) { _ad_hoc_relay_enabled = enabled; }
''')
    h=once(h,'private:','private:\n  bool _ad_hoc_relay_enabled = false;\n')
    c=once(c,'  return _prefs.isRepeatEn();','  return _ad_hoc_relay_enabled || _prefs.isRepeatEn();')
a='    if (!handleCommand(text, sender_timestamp, reply)) {'
c=once(c,a,'''    const char* local_only = text;
    while (*local_only == ' ') local_only++;
    if (strlen(local_only) > 4 && local_only[2] == '|') local_only += 3;
    while (*local_only == ' ') local_only++;
    if (!strncmp(local_only,"get relay",9) || !strncmp(local_only,"set relay",9)) {
      strcpy(reply,"Error: local CLI only"); return;
    }
'''+a)
a='  if (_prefs.getRadioPrefs()->handleCommand('
c=once(c,a,'''  // CUSTOM_RELAY_CLI_V1
  if (!strcmp(command,"get relay") || !strncmp(command,"set relay ",10)) {
    if (sender_timestamp != 0) { strcpy(reply,"Error: local CLI only"); return true; }
    if (!strcmp(command,"set relay on")) setAdHocRelayEnabled(true);
    else if (!strcmp(command,"set relay off")) setAdHocRelayEnabled(false);
    else if (strcmp(command,"get relay")) { strcpy(reply,"Usage: set relay on/off"); return true; }
    sprintf(reply,"> ad hoc relay %s; off-grid repeat %s",isAdHocRelayEnabled()?"ON":"OFF",_prefs.isRepeatEn()?"ON":"OFF");
    return true;
  }
'''+a)
hp.write_text(h);cp.write_text(c)
