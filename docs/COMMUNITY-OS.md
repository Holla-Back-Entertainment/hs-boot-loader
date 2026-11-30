# Community OS and mod covers

Records and SD Card include original HS Boot artwork for the projects below.
Download the OS or mod from its creator and follow their firmware and install
instructions. Artwork availability does not indicate HS Boot compatibility.
The preview ZIPs contain the loader and covers. Third-party software comes from
the linked projects.

![DSB and community covers](screens/community-covers.png)

| Project | Cover | Upstream |
|---|---|---|
| D.S.B | `dsb.png` | [Henry Skillz](https://www.henryskillz.com/dsb-guide) |
| Melodee | `melodee.png` | [Ellic Studio releases](https://github.com/keremimo/melodee-sample/releases) |
| MPC SXL | `sxl.png` | [Jsen Surreal alpha release and download](https://www.youtube.com/watch?v=qmQVvTvBr2c) |
| SampQOL OS | `sampqol.png` | [BeatOps and Snare Bes releases](https://github.com/snarebes/SampQOL-OS/releases) |
| MPC Simple | `mpc-simple.png` | [MPC Simple](https://mpcsimple.com/) |
| MPC 600 S | `mpc-600-s.png` | [LA-2500 releases](https://github.com/LA-2500/MPC-600-S/releases) |
| RHYTHMER OS | `rhythmer-os.png` | [Jazzy Rhythmer](https://jazzyrhythmer.github.io/mpc-sample/) |
| Am MOD | `am-mod.png` | [Aleksey Malykh releases](https://github.com/AlekseyMalykh/am-mod/releases) |
| GRIDZILLA | `gridzilla.png` | [Firmware 1.4](https://github.com/ZootedandRebooted/GRIDZILLA-1.4) · [Firmware 1.3](https://github.com/ZootedandRebooted/GRIDZILLA) |
| MaiaOS | `maiaos.png` | [Rosen releases](https://github.com/rosen-wav/MaiaOS---Mpc-Sample-CFW/releases) |
| Tape Workshop | `tape-workshop.png` | [bsauce42 releases](https://github.com/bsauce42/tape-workshop-mpc-sample/releases) |
| Beat-Train | `beat-train.png` | [David Rose releases](https://github.com/drose030/beat-train-mpc-sample/releases) |
| HS Tools | `hs-tools.png` | [Henry Skillz mod kit](https://github.com/Holla-Back-Entertainment/henryskillz-mpc-sample-mod-kit/releases) |
| DFOS | `dfos.png` | [Damon Flores release notes and download](https://getdfos.com/release-notes/) |
| hdslaveOS | `hdslaveos.png` | [hdslave releases](https://github.com/hdslave/hdslaveOS/releases) |
| MPCTRACKER | `mpc-tracker.png` | [Jeff Webb releases](https://github.com/jeffwebb-to/mpc-sample-tracker/releases) |
| KAOSAMPLE | `kaosample.png` | [kaosbeatz public beta](https://github.com/omarhuertasllc-ops/kaosample-beta) |
| mpc-minimod | `mpc-minimod.png` | [ioma8 releases](https://github.com/ioma8/mpc-minimod/releases) |
| EMBER-8 | `ember-8.png` | [Beatsofthings download](https://mpctoolkit.com/downloads/ember-8-hybrid-synthesizer-mod-for-akai-mpc-sample/) |
| Console | `console.png` | [briwil releases](https://github.com/briwil/console-mpc/releases) |
| EPICYCLE | `epicycle.png` | [Tubedigga releases](https://github.com/tubedigga/EPICYCLE/releases) |

HS Boot looks for bundled covers by common OS name and folder ID. If your OS
uses a different name, copy the matching PNG from `boot/art/` into its OS entry
folder as `dsb-cover.png`. You can use the same path for your own PNG artwork.
The standard covers are HS Boot illustrations. The Official edition includes
creator-supplied and creator-published artwork. See
[Official edition credits](../src/records/official/CREDITS.md).
The five classic hardware photographs are covered by their individual licenses
in [PHOTO-CREDITS.txt](../src/records/art/PHOTO-CREDITS.txt).


## Firmware notes

DFOS public beta V.0.1.105 targets stock firmware **1.3.0.12**.
See the [DFOS release notes](https://getdfos.com/release-notes/).
For the other entries, match the version and stock firmware specified by the linked
creator. Several entries are beta software, stock-app mods or standalone music apps.

## Melodee and MPC SXL

- **Melodee 0.10.8** is the MPC Sample release by Ellic Studio. Its creator
  lists stock firmware 1.3.0.12, 1.4.0.7 and 1.4.0.8. The 1.4.0.8 release
  notes exclude Melodee 0.7.1 and earlier. For HS Boot, place the release's
  inner `autorun` folder under the loader's OS directory as `melodee`.
  This is `autorun/os/melodee` on 1.3 and `os/melodee` on 1.4. Keep
  the files inside the entry together. See the
  [0.10.8 release](https://github.com/keremimo/melodee-sample/releases/tag/v0.10.8)
  and the [upstream quickstart](https://github.com/keremimo/melodee-sample/blob/main/docs/QUICKSTART.md).
- **MPC SXL Alpha v0.0** is by Jsen Surreal. The public alpha lists stock
  firmware 1.3.0.12 and 1.4.0.7. The download and manual are linked from
  the [creator's release video](https://www.youtube.com/watch?v=qmQVvTvBr2c).
  The [release index](https://samplemods.com/mod/sxl/) records a download size
  of about 3.7 GB and no public source repository. Follow the author's install
  guide for the program and sound library. A generic HS Boot folder drop-in
  for the public SXL archive has not been verified.
