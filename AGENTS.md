# Aoi YUME (EON LAB)

JUCE 기반 SF2 롬플러 플러그인 `Aoi YUME`. CMake 프로젝트이며 Git 저장소다.
upstream 저장소 이름은 EON-SF2(AgeOfDistortion)다.

## 빌드 / 테스트

CMakePresets가 있으므로 프리셋을 쓴다. 경로를 직접 추측하지 말 것.
프리셋은 모두 `Ninja` 제너레이터를 쓰므로 `ninja`가 PATH에 있어야 한다
(`brew install ninja`). 없으면 같은 빌드 디렉터리에 Makefile로 직접 구성한다.

```bash
cmake -S . -B build-plugin -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DX10_BUILD_TESTS=ON -DX10_BUILD_PLUGINS=ON
```

| 프리셋 | 빌드 디렉터리 | 용도 |
|---|---|---|
| `dev` | `build/` | 기본 개발·테스트 |
| `asan` | `build-asan/` | 메모리 오류 추적 |
| `plugin` | `build-plugin/` | 플러그인 포맷 빌드·검증 |

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

플러그인 포맷은 `plugins/rompler`에서 `juce_add_plugin`으로 정의되며
VST3 / AU / Standalone을 생성한다.

### 함정: NOT_BUILT

빌드하지 않은 상태로 `ctest --preset dev`를 돌리면 테스트 이름이
`x10_dsp_tests_NOT_BUILT-...`처럼 표시된다 (2026-09-02 확인).
이는 테스트가 없는 것이 아니라 **아직 빌드되지 않았다는 뜻**이다.
반드시 `cmake --build --preset dev`를 먼저 실행한다.

`plugin` 프리셋은 별개의 테스트 세트를 가진다 (ADAA 수치 검증 등).
DSP 정확도 관련 작업이면 `ctest --preset plugin`도 함께 확인한다.

### 함정: Skipped는 통과가 아니다

실제 SoundFont가 필요한 테스트는 `testdata/sf2/`가 없으면 Skipped로 끝나고
ctest는 그래도 "100% tests passed"를 출력한다. 이 디렉터리는 gitignore 대상이라
저장소에 없다. 코퍼스 없이 돌렸다면 Skipped 개수를 함께 보고한다.

필요한 파일명은 각 테스트 소스에 있다 (`plugins/rompler/test/`의
`test_sf2_playback.cpp`, `test_plugin_smoke.cpp`, `test_full_processor_cpu.cpp`,
`test_output_headroom_benchmark.cpp`, `test_preset_library.cpp`).

개인 작업용 사본이라 저장소에 커밋하지 않는다. 출처:

- Musical Artifacts (봇 차단이 있어 curl은 403. `artifacts.json?q=` 검색 API와
  stealth 브라우저 세션으로 받았다):
  - `Dr._Mario_64_Soundfont.sf2` — #9156 (996,940B)
  - `Voice_Erhu.sf2` — #9168 (966,570B). FluidSynth 기준 렌더와 레벨을 맞추는
    테스트라서 다른 빌드는 실패할 수 있다
  - `FFVIGM.sf2` — #8905 (5,503,470B)
  - `Korg_Triton_Strings_Ensemble_Soundfont.sf2` — #7928 (1,935,586B)
  - `Hot_Breather_HQ.sf2` — #9169 (3,007,190B)
  - `Super_Nintendo_Unofficial_update.sf2` — #560 (1,852,478B)
  - `Crystal Legacy.sf2` — #8836 (77,652,234B, Sonic Mania - Korg M1 Legacy)
- archive.org:
  - `Natural Stage.sf2` — 아이템 `live-hq-natural-sound-font-gm_202607` (836,038,682B)
  - `Studio Essentials.sf2` — 아이템 `SGM-V2.01` (247,406,594B)

받은 사본의 SHA-256 (다시 받았을 때 같은 파일인지 확인용):

```
97e87afe8b59709d9b8d0541e1043e1542fdcc2341490742cfb5764c1ceb18ed  Crystal Legacy.sf2
f31a22199c496660a0fc979bce487651c64c04c187e345f906d48b1526f08356  Dr._Mario_64_Soundfont.sf2
942a96fc27b70136942677419bca85622081bc3cc906ee1aef7d6adb71f06008  FFVIGM.sf2
3a54232f744f260b6742d01c492f313fb0cea8ee176f0a9708cd947e06c92fd0  Hot_Breather_HQ.sf2
8052b255cbae192f0df2605c07c70a0c8a67f3403add24a68177628923d86b12  Korg_Triton_Strings_Ensemble_Soundfont.sf2
5ed1b6a205686e43ead7386560c6610406b3cf4a0dfda230b89b8403dcf5efb7  Natural Stage.sf2
86f2dc4b6983257ce7f983e62afedd22ea35e6e53e3f391360d9f125ce1ea088  Studio Essentials.sf2
4dac36355a0d8b163e14a5ddb7f2a422db647610f507a9bada225755f39f7763  Super_Nintendo_Unofficial_update.sf2
6b283f09de74184cb763f3e1fa5f90f21271099cb89987a1ec8c8b1ce232c4e4  Voice_Erhu.sf2
```

## 완료 기준 (각각 별개의 증거다)

아래는 단계이지 대체재가 아니다. 앞 단계 통과가 뒷 단계를 보장하지 않는다.

1. 빌드 성공
2. `ctest` 통과 — 라이브러리 테스트는 `libs/{instrument,sf2,x10_dsp}/test`,
   플러그인 테스트는 `plugins/rompler/test`
3. `pluginval_vst3_strictness10` 통과 — CTest 타깃으로 등록되어 있다
   (`/Applications/pluginval.app`이 없으면 CMake 경고만 내고 이 테스트가 등록되지 않는다)
4. 호스트 로딩 확인 — `linecheck`로 VST3/AU를 검증한다(`~/dev/audio/knowledge/plugin-rules.md`).
   AU는 먼저 `auval -v aumu AoYu EONA`이 통과해야 한다
5. 실제 청취 확인

"빌드됐다"를 "동작한다"로 보고하지 말 것. 4·5단계는 사용자만 확인할 수 있으므로,
거기까지 못 갔으면 어디까지 검증했는지 명시한다.

## 실시간 오디오 제약

오디오 처리 경로(`processBlock` 및 그 하위)에서는 금지한다.

- 메모리 할당 / 해제
- 락, 뮤텍스, 대기
- 파일 I/O, 로깅

할당 검사는 `libs/instrument/test/support/AllocationGuard`를 쓰는 테스트가 맡는다.
위반 시 조용히 글리치가 나므로 테스트 통과 여부를 반드시 확인한다.

## 주의

- 파라미터 ID와 `PLUGIN_CODE`를 바꾸면 기존 프리셋·세션 호환이 깨진다.
  변경이 필요하면 먼저 사용자에게 확인한다.
- `tools/`의 패키징·설치 스크립트(`package_aoi_yume_macos.sh`,
  `package_aoi_yume_pkg_macos.sh`, `install_aoi_yume_macos.sh`)는 시스템에
  설치하거나 배포물을 만든다. 요청 없이 실행하지 말 것.
  `test_aoi_yume_packaging.sh`는 임시 디렉터리 안에서만 도는 픽스처라 실행해도 된다.
- `build*/`, `dist/`, `outputs/`는 산출물이다. 소스로 취급하지 않는다.
- 워크트리(`.worktrees/`)를 쓸 때가 있다. 작업 전 현재 체크아웃과 HEAD를 먼저 확인한다.

## 작업 시작 전

`git status`로 기존 변경을 확인한다. 더티 워크트리는 사용자 작업일 수 있으므로
보존하고, 겹치는 부분만 조심해서 다룬다. `git reset --hard`나
`git checkout --`는 명시적 요청 없이 쓰지 않는다.

## Git 리모트

- `origin` = `eefsowa-source/aoi-yume` — upstream의 포크
- `upstream` = `Dolceandgabanna03aw/EON-SF2` — PR은 여기로 보낸다
- 리모트별로 쓰기 계정이 다르다. 계정 맵은 공개 저장소에 두지 않는다.

