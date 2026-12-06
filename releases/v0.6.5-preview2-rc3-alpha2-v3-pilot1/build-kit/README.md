# Build kit for Angelo (Mac)

Revision 2: accepts LICENSE or license.txt and retains the existing server-authorized regional flood capability. The initial operator enrollment must remain zero-hop only. This is a source patch/build helper, NOT a flashable release. It requires the full existing public RC3 Alpha 2 tree. Do not use the credential-bearing Antipolo tree. The installer checks hashes against archived RC3 sources; it does not copy or output the configuration header. Read BUILD-NOTES.md and QUICKSTART.md before testing.

From this extracted kit directory:

    SRC="$HOME/meshbot-v065-rc2-build/source"
    python3 install.py --source "$SRC"
    python3 install.py --source "$SRC" --apply
    cd "$SRC"
    "$HOME/meshcore-flash/bin/python" -m platformio run -e heltec_v3_meshbridge_hotspot_pilot
    "$HOME/meshcore-flash/bin/python" -m platformio run -e heltec_v3_meshbridge_hotspot_pilot -t mergebin
    find .pio/build/heltec_v3_meshbridge_hotspot_pilot -maxdepth 1 -name '*bin' -print

The installer saves changed originals outside the source tree; restore both from the printed backup and remove the new partition CSV and manifest to roll back. Existing V4 environment is unchanged. Use an isolated copy if preferred. Do not apply twice.

Once compilation and merged generation pass, from the kit directory use:

    python3 package.py --source "$HOME/meshbot-v065-rc2-build/source" --merged /exact/path/to/generated/merged.bin

The script verifies app and partition placement inside the merged image, and packages it with operator instructions, SHA256 and the upstream LICENSE. It does not audit all compiled libraries or authenticate all build inputs. Confirm credential-free configuration and all applicable notices before sharing. Send the compile output first if uncertain. The friend needs only the resulting pilot ZIP, not the source tree or your credentials. Stop on any check failure; do not bypass safeguards.
