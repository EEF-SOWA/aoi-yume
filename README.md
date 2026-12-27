# Aoi YUME

**한국어** | [English](README.en.md)

Aoi YUME(*Blue Dream*)는 **EON Audio**에서 개발한 폴리포닉 SoundFont 2(`.sf2`) 롬플러 악기 플러그인입니다. 샘플 단위로 정확한 SF2 재생 엔진에 보이스별 비선형 새추레이션, 오버샘플링 마스터 버스(테이프 드라이브, 웨이브폴더, 레조넌트 로우패스 필터), 제로 레이턴시 포스트 버스 컴프레서, 스테레오 모듈레이션/타임 이펙트를 결합했습니다.

![Aoi YUME 인터페이스](docs/aoi-yume-ui.png)

*이 스크린샷은 저장소의 헤드리스 `ui_shot --demo` 도구를 사용해 실제 JUCE 에디터와 실시간 DSP 미터링으로 렌더링했습니다.*

## 다운로드

**[최신 릴리스 다운로드](https://github.com/EEF-SOWA/aoi-yume/releases/latest)**

| 플랫폼 | 파일 | 포맷 |
| --- | --- | --- |
| macOS (Apple silicon, macOS 15 이상) | `Aoi-YUME-macOS.zip` | VST3, AU, Standalone |
| Windows x64 | `Aoi-YUME-Windows-x64.zip` | VST3, Standalone |

설치 방법은 ZIP에 들어 있는 `INSTALL.txt`를 참고하세요. macOS 빌드는 ad-hoc 서명만 되어 있고 공증되지 않아 처음 실행할 때 차단될 수 있습니다. Windows 빌드는 GitHub Actions에서 자동으로 빌드하며, DAW에서 테스트하지 않았습니다.

ZIP에는 SoundFont가 들어 있지 않습니다. 설치한 뒤 **LOAD** 버튼으로 `.sf2` 파일을 불러오세요. Windows 빌드에는 팩토리 프로필도 포함되지 않습니다.

```text
MIDI + SF2 Voices (band-limited playback, ADSR, per-voice drive & filter)
  → CC7/CC11 Gain & CC10 Pan
  → Oversampled Bus (1x–8x: Tape Drive → Wavefolder → Resonant LPF)
  → Post-Bus Stereo-Linked Compressor (parallel Mix)
  → Host-Rate FX (Chorus → Reverb → Tempo-Synced 1/8D Ping-Pong Delay)
  → Output Trim / Mix → Zero-Latency Soft Safety Ceiling
```

오디오 콜백(`processBlock`)은 힙 할당, 락(lock), 파일 I/O, 로깅 없이 실행됩니다. SoundFont 로딩과 프리셋 전환은 메시지 스레드에서 처리된 뒤 atomic 핸드오프로 오디오 스레드에 전달됩니다.

## 포맷 및 요구 사항

- **포맷**: VST3, Audio Unit(`aumu`, subtype `AoYu`, manufacturer `EonL`), Standalone
- **플랫폼**: macOS(주요 타깃; 빌드 중 ad-hoc 서명 적용). 코어 C++20 라이브러리와 플러그인 타깃은 CI의 Ubuntu 24.04 환경에서도 빌드 및 테스트를 통과합니다.
- **빌드 도구**: CMake 3.22+, Ninja, C++20 컴파일러(macOS에서는 Xcode Command Line Tools)
- **의존성**: JUCE `8.0.14`, Catch2 `v3.7.1`, `melatonin_inspector`(Debug 인스펙터)가 CMake `FetchContent`를 통해 자동으로 내려받아집니다.

## 컨트롤 및 기능

### 보이스 (`SATURATION, FILTER & POLY`)

| 컨트롤 | 범위 / 옵션 | 기능 |
| --- | --- | --- |
| **DRIVE** | `0–100%` (기본값 `0%`) | 보이스별 비선형 새추레이션 양 (`0%`는 클린 바이패스) |
| **CURVE** | `Tanh`, `Tube`, `Transformer` (패널 표기 `XFMR`) | 보이스별 웨이브셰이핑 커브 |
| **VELOCITY > DRIVE** | `-100%` ~ `+100%` | MIDI 노트 벨로시티에 따른 보이스별 드라이브 스케일링 |
| **FILTER OFFSET** | `-4800` ~ `+4800 cents` | 보이스별 필터 컷오프 오프셋 (MIDI CC71에도 매핑) |
| **FILTER ROUTE** | `Pre`, `Post` | 보이스별 필터를 보이스 새추레이션 스테이지 앞 또는 뒤에 배치 |
| **POLYPHONY** | `1–128` voices (기본값 `32`) | 최대 동시 발음 수 |
| **LEGATO** | `Off`, `Legato` | 모노포닉 레가토 프레이징 (MIDI CC65에도 매핑) |

### 버스 (`TAPE, FOLD & OUT`)

| 컨트롤 | 범위 / 옵션 | 기능 |
| --- | --- | --- |
| **OS** | `1x`, `2x`, `4x` (기본값), `8x` | 마스터 버스 오버샘플링 배율; 하프밴드 필터 레이턴시를 호스트에 보고 |
| **TAPE DRIVE** | `0–100%` | 마스터 버스 테이프 스타일 새추레이션 |
| **FOLD** | `0–100%` | 마스터 버스 웨이브폴더 |
| **FILTER CUTOFF** | `20 Hz–20 kHz` (기본값 `20 kHz`) | 비선형 레조넌트 로우패스 필터 컷오프 (MIDI CC74에도 매핑) |
| **RESONANCE** | `0–100%` | 버스 로우패스 필터 레조넌스 |
| **OUTPUT TRIM** | `-24` ~ `+24 dB` (기본값 `-3 dB`) | 포스트 FX 출력 게인 트림 |
| **OUTPUT MIX** | `0–100%` (기본값 `100%`) | 소프트 세이프티 실링 직전의 선형 출력 레벨 스케일링 |

### 포스트 버스 컴프레서 (`COMP`)

6세그먼트 **GR** 미터(피크 홀드 지원)와 패럴렐 wet/dry 블렌드를 갖춘 제로 레이턴시 스테레오 링크 피드포워드 컴프레서입니다.

| 컨트롤 | 범위 | 기본값 |
| --- | --- | --- |
| **THRESHOLD** | `-48.0` ~ `0.0 dB` | `-18.0 dB` |
| **RATIO** | `1.0:1` ~ `12.0:1` | `3.0:1` |
| **ATTACK** | `0.1` ~ `100.0 ms` | `15.0 ms` |
| **RELEASE** | `20` ~ `1000 ms` | `180 ms` |
| **MAKEUP** | `-12.0` ~ `+18.0 dB` | `0.0 dB` |
| **COMP MIX** | `0–100%` | `0%` (기본값은 드라이 바이패스) |

### 엔벨로프 (`ADSR`)

4개 노브인 **ATTACK**(`0–100 ms`), **DECAY**(`0–100 ms`), **SUSTAIN**(`0–100%`), **RELEASE**(`0–100 ms`)와 동기화되어 드래그로 각 단계를 조절할 수 있는 인터랙티브 ADSR 그래프를 제공합니다.

### 이펙트 (`FX`)

컴프레서 이후 호스트 샘플레이트에서 동작합니다.

- **Chorus**: Rate (`0.05–5.0 Hz`), Depth (`0–100%`), Mix (`0–100%`)
- **Reverb**: Room (`0–100%`), Damp (`0–100%`), Mix (`0–100%`)
- **Ping-Pong Delay**: 템포 동기화 점8분음표(`1/8D`) 스테레오 딜레이, Feedback (`0–95%`), Mix (`0–100%`)

### SoundFont 로더, 프리셋 및 퍼포먼스

- **SF2 Presets 브라우저**: 로드된 `.sf2` 파일의 좌측 뱅크 선택기와 프로그램 목록을 제공하며, 하단 **SOUNDFONT** 독에 `LOAD` 버튼, `BB : PPP` 표시부, 16세그먼트 피크 홀드 **OUT** 미터를 배치했습니다(실링 작동 시 최상단 세그먼트가 빨간색으로 래치되며 클릭하여 리셋할 수 있습니다).
- **Preset Library 오버레이 (`PRESETS`)**: 카테고리 필터, 미저장 변경 표시(`*`), 저장/버리기/취소 확인 창을 지원하는 검색 가능한 JSON 프리셋 브라우저(`.eonpreset`)입니다. 사용자 프리셋은 macOS에서는 `~/Library/EON SF2/Presets`, Linux에서는 `~/.config/EON SF2/Presets`에 저장됩니다.
- **팩토리 프로필**: `Contents/Resources/Presets/`에 읽기 전용 팩토리 프로필 2종이 포함됩니다.
  - `Aoi Clear` — 깔끔하고 집중된 기본 레퍼런스 프로필 (`Drive`/`Tape`/`Fold` `0%`, 은은한 코러스/리버브, `-3 dB` 트림; 오버샘플링은 엔진 레벨 설정 유지).
  - `Aoi Character` — 따뜻하고 색채감 있는 프로필 (적당한 보이스 드라이브, 테이프 새추레이션, 버스 레조넌스, 패럴렐 컴프레션, 깊은 공간감, `0 dB` 트림으로 레벨 매칭).
- **퍼포먼스 & MIDI**: 53키 온스크린 키보드(`C2–E6`), 스프링 복귀식 **PITCH** 휠(`±2 semitones`), **MOD** 휠(최대 `50 cents` 비브라토)을 제공하며, Pitch Bend, CC1(Mod), CC7(Volume), CC10(Pan), CC11(Expression), CC64(Sustain), CC65(Legato), CC71(Voice Filter Offset), CC74(Bus Filter Cutoff), All Notes/Sound Off 호스트 MIDI 메시지를 지원합니다.

## 빌드 및 테스트

CMake 프리셋은 `CMakePresets.json`(`dev`, `asan`, `plugin`)에 정의되어 있으며 모든 프리셋은 Ninja를 사용합니다.

### 코어 DSP 및 SF2 라이브러리 (빠른 사이클, JUCE 다운로드 없음)

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

### 전체 플러그인 타깃 (VST3, AU, Standalone) 및 테스트

```sh
cmake --preset plugin
cmake --build --preset plugin
ctest --preset plugin --output-on-failure
```

참고:
- 실제 SoundFont 테스트 픽스처는 Git에 추적되지 않는 `testdata/sf2/` 디렉터리에 위치합니다. 새로 클론한 환경에서도 `testdata/sf2/` 없이 모든 합성 뱅크, DSP, UI, 할당 가드(allocation-guard) 테스트를 빌드하고 실행할 수 있으며, 실제 `.sf2` 파일이 필요한 테스트는 해당 디렉터리가 없을 때 자동으로 건너뜁니다.
- `testdata/sf2/`에 `Crystal Legacy.sf2`, `Natural Stage.sf2`, `Studio Essentials.sf2`가 존재하는 경우, macOS 포스트 빌드 단계에서 `Contents/Resources/Presets/`의 팩토리 프리셋과 함께 `Contents/Resources/SoundFonts/`에 번들링한 뒤 각 번들에 ad-hoc 서명을 적용합니다.
- 호스트 창 없이 UI를 오프스크린 렌더링하려면 다음 명령을 실행합니다.

```sh
./build-plugin/plugins/rompler/ui_shot --demo docs/aoi-yume-ui.png 1040 670
```

## 패키징 안내 (macOS)

패키징 및 설치 스크립트는 `tools/`에 있습니다.

- `tools/package_aoi_yume_macos.sh` — 번들 식별자, 번들링된 SoundFont, 코드 서명을 검증한 뒤 `dist/Aoi-YUME-macOS.zip`과 매니페스트를 생성합니다.
- `tools/package_aoi_yume_pkg_macos.sh` — `/Library/Audio/Plug-Ins/VST3`, `/Library/Audio/Plug-Ins/Components`, `/Applications`에 설치하는 macOS `.pkg` 인스톨러(`dist/Aoi-YUME-macOS.pkg`)를 생성합니다. Developer ID Installer 서명이 필요하면 `PKG_SIGN_IDENTITY`를 지정하며, 미지정 시 미서명 패키지로 생성됩니다.
- `tools/install_aoi_yume_macos.sh` — 기존 사용자 번들을 백업한 뒤 빌드된 VST3와 AU를 `~/Library/Audio/Plug-Ins/`에 설치합니다.
- `tools/test_aoi_yume_packaging.sh` — 시스템 디렉터리를 변경하지 않고 임시 디렉터리에서 격리된 패키징 픽스처 테스트를 실행합니다.

## 검증

아래 결과는 현재 리비전(macOS arm64, `build-plugin`, 로컬 `testdata/sf2/` 코퍼스 존재 환경)에서 직접 실행하여 확인한 내용입니다.

| 항목 | 대상 | 결과 |
| --- | --- | --- |
| `cmake --build --preset plugin` | VST3, AU, Standalone, `rompler_tests`, `ui_shot` | Pass (exit `0`, 컴파일러 경고 0건) |
| `ctest --preset plugin --output-on-failure` | 전체 217개 테스트 (DSP, instrument, SF2, rompler, `pluginval_vst3_strictness10`) | Pass (`217/217` passed, `0` skipped) |
| `pluginval --strictness-level 10` (VST3) | `build-plugin/.../VST3/Aoi YUME.vst3` (`EON Audio: Aoi YUME v0.1.0`) | Pass (exit `0`, CTest `pluginval_vst3_strictness10`으로 실행) |
| `codesign --verify --deep --strict` | 빌드된 VST3, AU, Standalone 번들 | Pass (exit `0`, ad-hoc 서명) |
| `./tools/test_aoi_yume_packaging.sh` | 임시 ZIP / `.pkg` / 설치 픽스처 | Pass (exit `0`) |
| `ui_shot --demo docs/aoi-yume-ui.png 1040 670` | 오프스크린 에디터 렌더링 (`1040×670`) | Pass (exit `0`) |
| `pluginval` (AU) & `auval -v aumu AoYu EonL` | 새로 빌드된 AU (`EON Audio: Aoi YUME`) | **미검증 (Unverified)** — 새 빌드를 설치하기 전까지 macOS `AudioComponentRegistrar`가 `~/Library/Audio/Plug-Ins/Components/`의 기존 설치된 AU를 참조함 |
| DAW 호스트 로드 및 청음 (REAPER) | 호스트 내 VST3 / AU | **미검증 (Unverified)** — 수동 DAW 확인 필요 |

## 알려진 제한 사항

- **코드 서명 및 공증(Notarization)**: 번들은 ad-hoc 서명(`codesign --sign -`)만 적용되어 있으며 `.pkg` 인스톨러는 기본적으로 미서명 상태입니다. Apple Developer ID 서명 및 공증은 포함되어 있지 않습니다.
- **번들 SoundFont**: macOS 패키징 스크립트가 참조하는 3개 SoundFont 뱅크는 서드파티 SF2 샘플 팩의 재배포 제한으로 인해 추적되지 않는 `testdata/sf2/`에 위치합니다. 새로 클론한 저장소도 번들 SoundFont 없이 정상 빌드되며, **LOAD** 버튼으로 로컬 `.sf2` 파일을 불러올 수 있습니다.
- **시스템 서체**: UI는 폰트 바이너리를 내장하지 않고 macOS 시스템 폰트(`Avenir Next`, `DIN Alternate`, `Snell Roundhand`)를 사용하여 렌더링합니다.
- **호스트 / OS 지원 범위**: AAX와 CLAP 포맷은 빌드되지 않습니다. Windows 빌드는 테스트하지 않았습니다. 업데이트된 번들에 대한 Audio Unit 검증(`auval`)과 REAPER 호스트 청음은 로컬 설치 후 확인이 필요합니다.

## 라이선스

Aoi YUME는 GNU Affero General Public License v3.0(AGPLv3) 라이선스 하에 배포됩니다. 자세한 내용은 [LICENSE](LICENSE)를 참고하시기 바랍니다.

- **JUCE (`8.0.14`)**: `X10_BUILD_PLUGINS=ON` 설정 시 CMake를 통해 내려받으며 GNU AGPLv3 라이선스 하에 사용합니다.
- **선택 폰트 문서**: `docs/fonts/licenses/`에는 사용자 설치 후보 폰트(`IBM Plex Mono`, `IBM Plex Sans Condensed`, `Space Grotesk`)의 SIL Open Font License 1.1 전문이 포함되어 있으며, 해당 폰트들은 플러그인 바이너리에 번들링되지 않습니다.
