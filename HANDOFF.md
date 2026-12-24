# HANDOFF – COLLAPSE VST (Stand 8.12.2026, Branch collapse-v1)

## Entscheidungen von swtdr34mz
- Umfang: **Erweitert** – 8 Instrumente (FM-1-Sechs + PLATE + STRING), alle Seiten direkt im Panel, 64 Steps, PERFORM, GM-Noten, Einzelausgänge, DAWLESS/DAW.
- Look-Stand 8.12. 13 Uhr (nach swtdr34mz' Feedback): Formen aus der Natur statt Kreisen (Linse = Nautilus-Schale mit Goldene-Spirale-Kammern, Display = Ei-Mündung mit Metalllippe, Dornen im goldenen Winkel, MASS/CHAOS-Rosetten nach Phyllotaxis, Lichtadern als verzweigte Bäume), Laser-Grün (LUMIDIUM-Referenz), altes olivgraues Alien-Metall mit Abrieb/Patina/Schmutz (Zepter-Referenz), Kupplungen/Spiralen an Kabeln, jedes Bedienelement ein Unikat, Display filmisch (keine Kaustik/kein Wabern), Display-Licht leuchtet ins Metall. swtdr34mz will es weiter 'alienhafter' und hochwertig wie im Film.
- Look (nach 4 Runden Entwürfen): **Skizze B „Alien Pod“** aus docs/look (K-Jofol-Winamp-Skin-Stil: Rauchchrom, organische runde Module, runde Linsen-Displays mit Teal-LCD, Chrom-Knopf-Cluster, Leuchtbögen) **plus Biomechanik**: gerippte, knochenartige Gelenke zwischen den Modulen, Kabel/Sehnen, Lichtadern – „wie von einem anderen Stern“. Referenzen waren K-Jofol/Winamp-Skins, Alien-Cockpits, Y2K-Sony (nur als Stimmung; keine Fremdbilder im Repo).
- Plugin-Standard (Skill swtdr34mz-plugin-standard) gilt komplett.

## Stand
- `dsp/fm1/`: Original-Engine der FM-1-Firmware (Repo COLLAPSE, Commit in FROM_COMMIT) – nur Referenz.
- `dsp/core/`: dieselbe Engine als C++-Klasse (`collapse::Core`, eine pro Instanz). **Bitgenau geprüft** gegen das Original (Abweichung 2e-7). Neu: PLATE, STRING, `eng_hit_at` (samplegenau, mit Halbton für STRING), `eng_host`/`eng_host_step` (DAW-Transport), Float-Ausgang + Einzelsignale.
- `dsp/patterns.cpp`: 16 Patterns (8 FM-1 + PLATE/STRING-Spuren, 8 neue), `factory_load`.
- `dsp/Resampler.h`: Engine läuft fest bei 44,1 kHz (Klang wie auf dem Gerät), Sinc-Resampler zur Host-Rate.
- `src/`: Prozessor fertig (Parameter für alle Knöpfe, Slots, Pattern-Dateien, MIDI, Host-Sync mit Swing, Einzelausgänge, Latenz gemeldet).
- `src/ui/`: GUI v1 im Alien-Pod-Biomech-Look (Look.cpp: Hintergrund einmal pro Größe gerendert; Panel.cpp: Linse mit Hologramm-Netz, Transport-Cluster, MASS/CHAOS, Pod mit 8 Tabs oder STUDIO (alle Regler), Sequencer-Pod mit Pads, Mutes, Steps/Seiten, PERFORM-Pads, Pattern-Fenster mit SAVE/LOAD/RESET, Section Zoom, Tooltips, ?-Knopf). Bild: docs/panel.png. Seit 8.12. mittags: Organic.cpp (Höhenfeld-Beleuchtung, Schleim, schmelzendes Flüssigmetall mit Tropfen, Korrosion/Dellen, Samenkapsel-/Augen-Potis, Membran-Pads), BioDisplay.cpp (Displays als lebende Leuchtzell-Kolonie: unregelmäßige Waben, Herzschlag-Welle statt Frames, Nachleuchten, Flackern), Glow-Pass (enger Halo + weiter Bloom), jeder Poti pulsiert anders (Atmen/Herzschlag/Flackern/umlaufendes Licht), Augen mit Sakkaden. Snapshot: `-DCOLLAPSE_SNAPSHOT=ON`, `CollapseShot out.png [scale] [section] [studio]`.
- Baut lokal (Linux, VST3). CI-Workflows von DRUMFRUIT übernommen (Namen angepasst), noch nicht gelaufen.
- Repo ist **privat** – vor dem Release öffentlich machen (sonst können User nicht laden).
- 22.12.2026: Die DAW-Position läuft durch `src/HostClock.h` (jeder Block beginnt genau, wo der letzte endete; Loops werden mitgegangen). Prüfen: `SEQTEST=1 CollapseShot`.

## Nächste Schritte
1. swtdr34mz' Feedback zur GUI v1 einarbeiten. Offen: echtes SWTDR34MZ-Logo als Bild (jetzt Text), mehr Biomechanik falls gewünscht. Weitere Skins: erst in der Woche ab 14.12.2026 (swtdr34mz, 8.12.); bis dahin nur dieser eine Skin, kein COLOR-Parameter.
2. tests/: Engine-Tests (Port = FM-1, alle Patterns endlich ≤ -3 dBFS, Gehörschutz, Release-Länge, Host-Steps samplegenau, Resampler) + render_demo.
3. Manual (tools/manuals im Homepage-Repo), Homepage-Karte (Drum Machines, eigene Idee → ohne „in the spirit of“), PR mit Label `hold` (neues Plugin).

## Sound (8.12.)
- swtdr34mz: mehr Bass/Kick, nicht zu experimentell, aber keine 808. Umgesetzt als Plugin-Schicht (FM-1-Engine unverändert): plugin_voicing() in dsp/patterns.cpp (Kick/Bass lauter, Kick tiefer/länger/weniger Bounce, Kick auf 1 und 3, Bass auf 1, DRIFT/GLITCH halbiert) und WEIGHT-Regler (Low-Shelf 70 Hz bis +9 dB, Soft-Knee, Standard Mitte) im CLOCK-Tab.
- Umgesetzt (8.12., swtdr34mz' Okay über Kontingent): WIDTH (zweites Mikro je Körper, side_mic() im Kern, width 0 = FM-1 exakt), neuer Hall (8-Linien-FDN, eng_hq_space, im Plugin an), GLUE (Bus-Kompressor + Band im Prozessor). Neuer Tab MIX (WIDTH, GLUE, WEIGHT, VOLUME), CLOCK nur BPM/SWING.
- 16x Anti-Aliasing (8.12., swtdr34mz): dsp/core/Oversample.h (4 Halfband-FIR-Stufen, ~80 dB, feste Latenz 47 Samples). Im Kern hinter eng_aa(true): jede Körper-Sättigung (drive_clip, tanh) und Master-DRIVE; im Plugin GLUE-Band und Ausgangs-Knee; Einzelausgänge werden passend verzögert, Latenz gemeldet. CRUSH bleibt absichtlich ungefiltert, Limiter am Ende ebenfalls. Test: Aliasing bei 15 kHz von -11.7 dB auf -112.5 dB; FM-1-Identität (aa aus) weiter 2.4e-7. CPU: Kern 4.3 % → 13.6 % eines Kerns (Cloud-Linux).
- Nächstes Level, Vorschlag an swtdr34mz (wartet auf Entscheidung): (a) MEMBRANE: 2D-FDTD-Fell mit Luftkessel und Snare-Teppich-Kollision (Bilbao/Torin), als neue Kick/Snare-Körper; (b) PLATE als nichtlineare von-Kármán-Platte (Echtzeit-Gong, Bilbao et al. DAFx23); (c) modale Körper mit nichtlinearer Kopplung (Ducceschi). Empfehlung a, dann b.

## 8.12. nachmittags (swtdr34mz' Feedback)
- STOP-Pfeifen: Ursache = HATS-Körper wurde vom Netz (lange Kick, Voicing-Kick-Steps) zu einem Dauerton ~7 kHz angeregt. Fix: eng_guard(true) im Kern (Körper ohne Anschlag blenden nach HOLD aus und werden zurückgesetzt; gestoppt max. 2,5 s; Kick→Hats-Kopplung ×0,3). Test: alle Patterns 3,5 s nach STOP still.
- Gehörschutz/Ton im Prozessor (gewünscht: mittig/schmierig/fett): Glocke +3 dB 420 Hz, High-Shelf -5 dB 4,5 kHz, LP 11,5 kHz, dynamische Höhenbremse >5 kHz bis -12 dB, DC-Blocker, Limiter ab -9 dBFS, Decke -3 dBFS (16x), NaN → Stille. Hats -14, Glitch -8 im Voicing.
- DAW-Modus (G_SEQMODE) komplett entfernt; Fußzeile ohne SEQUENCER/DAWLESS-Text; STUDIO = leuchtende Zelle (Pod); SWTDR34MZ eingeprägt (echtes Logo noch offen).
- Tropfen: nicht mehr ins Hintergrundbild gebacken, sondern Panel::drawDrips (wachsen, schnüren ab, fallen). Kanten von Knöpfen/Pods weich (Feder 1,6 px, Rand rollt ab, Steigung begrenzt).

## Wichtig
- **Noch nichts releasen** (swtdr34mz, 8.12.2026): PR #1 bleibt Entwurf mit Label `hold`.

- 8.12.: Builds nur Windows (Mac bis 1.1.2027 gestrichen, Linux aus) in build.yml. PR #1: Labels hold+beta, mac entfernt. Beta-Post braucht noch: Homepage tools/beta.py ohne Mac-Pflicht + COLLAPSE-VST in der Liste, und das Repo öffentlich (oder eigenes Secret DISCORD_WEBHOOK_BETA).

- 8.12. abends: Panel = swtdr34mz' freigegebenes Bild (tools/skin/reference.png). tools/skin/make_skin.py macht daraus resources/skin (Hintergrund ohne Live-Texte, Knopf-Glas zum Drehen, Steps, Pillen). Live-Teile in src/ui/Skin.inc (Koordinaten = Bildpixel). Studio-Ansicht ist im Bild nicht vorgesehen und nicht erreichbar. Altes prozedurales Panel bleibt im Code (studio-Pfad).
- 8.12. 19:36: Bewegung abgenommen ("kann man so lassen"): drehende Knöpfe (Körper dreht, Raumlicht + Glanz bleiben), Gehirn als eigene Ebene schwebt mit Kaustik + Teilchen in 3 Tiefen, Säure fließt/pocht in swtdr34mz' markierten Bereichen (flow0-12, tools/skin/make_skin.py FLOW), 15 Tropfen fallen. Windows-Builds + Standalone nur für Betas (Artefakt *-Windows-Standalone, Homepage beta.py postet es mit).
- Offen: Reiter heißt SOUND statt CONFIG (swtdr34mz fragen falls gewünscht), Studio-Ansicht im Skin nicht erreichbar, CPU auf swtdr34mz' PC ungeprüft, Manual + Homepage-Karte vor Release, kein Release ohne swtdr34mz' OK.
- 8.12.: FL-Studio-Absturz beim Schließen = Skin lag in einem static SharedResourcePointer (Bilder lebten bis zum Entladen der DLL). Jetzt Panel-Member. Regel: nie static für JUCE-Bilder/Fonts/Threads.
