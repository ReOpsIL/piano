# Reference piano recordings: sources, licenses, attribution

Single-note grand piano recordings used as calibration references (partials,
inharmonicity, decay, spectra). Downloaded 2026-11-05. The original files are in
`<source>/raw/`. The converted files are in `<source>/wav/`, as 48 kHz, 24-bit PCM
WAV with the original channel count (stereo) and the leading silence trimmed to
about 20 ms before the onset. `manifest.json` lists every file with its metadata
and analysis fields.

## 1. University of Iowa Electronic Music Studios: Musical Instrument Samples (MIS), Piano

- Instrument: Steinway & Sons Model B.
- Performer: Evan Mazunik. Recorded November 5 and 27, 2001, at the 2017 Voxman
  Music Building, University of Iowa. Technician: Michael Cash.
- Microphones: 2x Neumann KM 84. The left mic is 8" above the centre of the bass
  strings and the right mic is 8" above the centre of the treble strings. Signal
  chain: Mackie 1402-VLZ mixer into a Panasonic SV-3800 DAT. Format: 16-bit,
  44.1 kHz, stereo. Non-anechoic recording.
- Dynamics: pp, mf, ff.
- Index page: https://theremin.music.uiowa.edu/MISpiano.html
- File URL pattern: `https://theremin.music.uiowa.edu/sound%20files/MIS/Piano_Other/piano/Piano.<dyn>.<note>.aiff`
- **License / terms** (verified on https://theremin.music.uiowa.edu/MIS.html):
  "Since 1997, these recordings have been freely available on this website and
  may be downloaded and used for any projects, without restrictions."
- **Attribution** (requested courtesy, not legally required):
  University of Iowa Electronic Music Studios, Musical Instrument Samples
  (Lawrence Fritts, Director), https://theremin.music.uiowa.edu/MIS.html

## 2. Salamander Grand Piano V3 (Yamaha C5) by Alexander Holm

- Instrument: Yamaha C5 grand.
- Microphones: 2x AKG C414 in an AB pair about 12 cm above the strings. Format:
  48 kHz, 24-bit, stereo.
- 16 velocity layers, sampled every minor third from the lowest A (A, C, D#, F#).
  Layers used here: v4, v8, v12 and v16.
- Per-file source: the GitHub mirror https://github.com/sfzinstruments/SalamanderGrandPiano
  (`Samples/<note>v<layer>.flac`, raw URL
  `https://raw.githubusercontent.com/sfzinstruments/SalamanderGrandPiano/master/Samples/`).
  The mirror's LICENSE file is the full CC-BY 3.0 Unported text. The downloaded
  file sizes match the GitHub API listing.
- Original release: https://archive.org/details/SalamanderGrandPianoV3. Also on
  https://freepats.zenvoid.org/Piano/acoustic-grand-piano.html, but the full 48 kHz
  archives there are 742 MB (SFZ+FLAC) and 1.26 GB (WAV tar.xz). Neither was
  downloaded, because per-file access was available.
- **License**: Creative Commons Attribution 3.0 Unported (CC-BY 3.0),
  https://creativecommons.org/licenses/by/3.0/
- **Required attribution** (use when redistributing or publishing derived material):
  "Salamander Grand Piano V3 by Alexander Holm, licensed under CC-BY 3.0
  (https://creativecommons.org/licenses/by/3.0/). Source:
  https://archive.org/details/SalamanderGrandPianoV3"

## Known issues found during verification (pitch check of partials)

- Iowa `Piano.ff.A0.aiff` actually contains A#0 (f0 about 28.75 Hz). It is stored as
  `iowa/wav/As0_ff.wav`, and the Iowa set has no true A0. The lowest notes available
  are pp A#0, mf B0 and ff A#0.
- Iowa `Piano.pp.C1.aiff` contains B0, with the same audio content as
  `Piano.pp.B0.aiff`. It was replaced by `Piano.pp.Db1.aiff` (`Cs1_pp.wav`) and
  was not kept.
- Iowa `Piano.ff.Bb0.aiff` and `Piano.ff.B0.aiff` both contain C1. They were not
  used.
- Iowa `Piano.mf.C8.aiff` actually contains B7 (about 4055 Hz). It is stored as
  `iowa/wav/B7_mf.wav`.
- Salamander `C8v*.flac` has its fundamental at about 4410-4435 Hz, which is
  +90 to +100 cents relative to equal-tempered C8 (A7 measures +37 cents). It is
  either heavily stretched or a C#8. Measure f0 directly.
- Salamander v16 peaks are all at about -1.5 dBFS, which suggests per-layer gain
  normalization. Do not read absolute levels across layers as physical.
- Iowa: the noise floor (DAT hiss/room) is about -60 to -65 dBFS in 5 ms peak
  terms. pp notes peak at only -29 to -43 dBFS, so their usable SNR is only about
  20-35 dB. The files run long (up to 76 s), mostly noise after the decay.
- Salamander: the noise floor is about -65 to -75 dBFS and the tails decay to
  about -70 to -85 dB at the end of the file. The files are 3 s (C8) to 26 s (A0)
  long.

## Processing notes

- Conversion used ffmpeg 48 kHz/24-bit (`pcm_s24le`). The Iowa files were
  resampled from 44.1 kHz with swr (filter_size=128, cutoff 0.97), so they have
  no content above about 21.4 kHz. The Salamander files were already 48 kHz/24-bit,
  so they were only trimmed and re-wrapped.
- Leading trim: the detection threshold is the larger of 2% of the file peak and
  4x the noise floor (the 5th percentile of the 5 ms frame peaks). The onset is the
  first sample above half that threshold, and the WAV starts 20 ms before it.
- No gain change, normalization, fade or tail trim was applied.
- Note names in WAV file names use sharps with `s` (for example `Fs1`, `As0`).
  `requested_note` in the manifest records any substitution.
