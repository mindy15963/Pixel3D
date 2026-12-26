# Pixel3D

3D 모델의 동작을 편집하고 픽셀 이미지와 스프라이트 시퀀스를 만드는 도구 모음입니다.

- **Pixel3D** — 모델, 애니메이션, 장면 및 스프라이트 편집
- **MP2MM** — 영상, GIF, PNG 및 유튜브 입력을 모델용 동작 JSON으로 변환

## 이름과 구성

**Pixel3D**는 3D 모델을 편집하고 픽셀 이미지를 만드는 도구입니다. **MP2MM**은 영상에서 모델 동작 데이터를 만드는 변환기입니다.

예를 들어 춤 영상을 MP2MM에서 동작 데이터로 바꾸고, Pixel3D에서 3D 모델에 적용해 스프라이트 이미지로 저장할 수 있습니다.

## 실행

[Pixel3D](release/Pixel3D/Pixel3D.exe)를 실행하세요.
MP2MM을 단독으로 열려면 [MP2MM](release/Pixel3D/mp2mm/mp2mm.exe)를 실행하세요.
`resources/`와 `mp2mm/`는 Pixel3D 실행 파일 옆에 유지하세요.

1. Pixel3D에서 모델을 불러오고 선택합니다.
2. 타임라인의 **MP2MM** 버튼을 누르고 원본을 변환합니다.
3. 저장한 JSON을 Pixel3D에서 가져와 모델의 Animation으로 선택합니다.
4. 분리된 기계 부품 모델은 Properties의 **Rigid parts for MP2MM**를 사용합니다. 일반 피부 메시가 뻣뻣하면 끄세요.
5. 프레임 범위와 출력 크기를 설정한 뒤 File → Export에서 ZIP 또는 PNG 파일 시퀀스를 선택합니다.

### 뼈대 없는 T포즈

대칭 인체 T포즈 모델에는 가져올 때 뼈대와 피부 가중치를 추정합니다. 손 영역의 기하를 이용해 양손의 손가락 관절도 추정합니다. 손가락 랜드마크가 들어 있는 MP2MM JSON을 해당 보조 리그 모델에 가져오면 Pixel3D가 손가락 회전을 자동으로 복원합니다. 리그는 근사치이므로 손가락이 붙어 있거나 모델 방향이 다르면 변형이 부정확할 수 있습니다. 이전 버전에서 가져온 모델은 FBX를 다시 가져와야 합니다. 손 랜드마크가 없는 구형 JSON은 영상에서 다시 변환해야 합니다.
Y축 위쪽, +Z 앞쪽을 기준으로 하므로 방향이 다르거나 비인간형 모델은 별도 리깅이 필요할 수 있습니다.
원본 FBX는 변경하지 않습니다.

### 영상과 재질

- 유튜브 주소는 네트워크와 영상 접근 권한이 필요합니다. 미리보기를 읽지 못하면 썸네일을 표시합니다.
- 긴 영상은 Analyze every N frames를 2~3으로 설정해 분석량을 줄일 수 있습니다. 빠른 동작에는 1이 더 정확합니다.
- Show Result를 끄면 변환 중 미리보기를 생략합니다.
- HUMANOID 예제의 색상을 표시하려면 FBX 옆에 재질 JSON과 참조 이미지를 유지하세요.
- FBX 내보내기는 애니메이션 전용입니다.

### 팔과 손 동작 재변환

양팔 하트와 따봉처럼 팔꿈치가 굽는 동작은 MP2MM에서 팔꿈치 방향과 손목 방향을 함께 사용합니다. 손목은 손바닥 랜드마크로 회전을 추정합니다. 최신 Pixel3D의 T포즈 보조 리그는 팔과 몸통 사이의 가중치를 제한합니다. 개선된 동작을 사용하려면 FBX를 다시 가져오고 MP2MM에서 영상을 다시 변환하거나 웹캠으로 다시 녹화하세요. 기존 JSON에는 원래 팔꿈치 위치가 없어 이전 팔 회전을 정확하게 복원할 수 없습니다.

### 추가 구현 기능

- **관절 보정** — 팔꿈치와 무릎에 두 뼈 길이를 유지하는 해석적 IK와 굽힘 제한을 적용합니다. 가려진 관절이나 특이한 포즈는 추정 오차가 남을 수 있습니다.
- **손가락 추적** — MP2MM은 MediaPipe Hand Landmarker로 손을 추적합니다. 웹캠 창에서 감지 상태와 매핑된 손가락 뼈 수를 확인하세요. 영상 변환에서는 Track individual fingers를 켜세요. JSON의 프레임별 hands에는 감지된 21개 손 랜드마크가, bones에는 모델에 매핑된 손가락 회전이 기록됩니다. 손가락 뼈가 없는 모델은 랜드마크만 저장되며 Pixel3D 메시의 손가락은 움직이지 않습니다. 손가락이 실제로 움직이려면 각 손가락 관절과 스킨 가중치가 있는 FBX를 불러오세요.
- **실시간 웹캠 녹화** — Pixel3D에서 리깅된 모델을 선택하고 Animation의 Live webcam을 누르세요. 전용 MP2MM 창에서 카메라가 준비되면 Start recording을 누르고 JSON 저장 위치를 선택합니다. 동작을 마친 뒤 Stop recording을 누르면 실제 경과 시간에 맞춘 JSON이 저장되고 Pixel3D에 자동 적용되어 재생됩니다. 타임라인에서 재생을 멈추거나 다시 재생할 수 있습니다. 연결 종료는 Pixel3D의 Stop webcam에서 관리하며, 연결 중에는 MP2MM 중복 실행이 비활성화됩니다. MP2MM을 단독 실행하면 기존 변환 화면을 사용할 수 있습니다. 카메라 권한이 필요합니다. 자세가 한 번도 감지되지 않으면 저장에 실패하며 기존 파일은 유지됩니다. 녹화 중 웹캠을 종료하면 그때까지의 동작을 저장합니다.
- **픽셀 색상 제한** — Properties → Pixelate의 RGB levels/channel로 시퀀스 PNG의 채널별 색상 단계를 제한합니다. 0 또는 1은 비활성화이며 2단계는 최대 8색입니다. 투명도는 유지합니다.
- **노멀 맵** — 같은 곳에서 Export view-space normal maps를 켜면 시퀀스 내 각 프레임에 *_normal_번호.png가 추가됩니다. 노멀은 카메라 좌표계의 XYZ를 RGB로 변환하며 PNG 또는 ZIP 출력에 함께 저장됩니다.
- **FBX** — File → Export에서 선택한 애니메이션을 FBX로 내보낼 수 있습니다. 모델 메시 자체는 별도로 원본 FBX를 사용하세요.

손 모델은 Google의 [MediaPipe Hand Landmarker 모델](https://developers.google.com/edge/mediapipe/solutions/vision/hand_landmarker)을 사용합니다.

웹캠 입력은 로컬에서 처리합니다. 녹화 애니메이션은 선택한 경로에 한 번만 저장됩니다. Pixel3D는 저장된 파일을 직접 읽습니다. `.pixel3d-live/`에는 연결 중 임시 자세와 파일 경로 알림만 생성됩니다. `model.json`은 모델의 뼈대 정보로 녹화 파일과 별개입니다.

## 폴더 구성

| 위치 | 용도 |
| --- | --- |
| `release/Pixel3D/` | Windows 실행판, 리소스 및 MP2MM |
| `src/` | Pixel3D C++ 소스 |
| `mp2mm-src/` | MP2MM Python 소스와 포즈 모델 |
| `mp2mm_hooks/` | MP2MM 패키징 지원 |
| `resources/` | 편집기 원본 리소스 |
| `samples/`, `screenshot/`, `note/` | 예제와 참고 자료 |
| `tests/`, `tools/` | 테스트와 점검 도구 |
| `build-native/`, `build/` | 개발 빌드와 패키징 작업 파일 |
| `mp2mm-env-313/` | 기존 경로를 유지한 Python 개발 환경 |
| `_archive/` | 이전 실행판과 이름 변경 전 소스 백업 |

## 개발

Windows에서는 CMake, C++17 컴파일러, Ninja가 필요합니다. 새 저장소에서는 하위 모듈을 준비하세요.

~~~powershell
git submodule update --init --recursive
cmake -S . -B build-native -G Ninja
cmake --build build-native
~~~

개발 실행판은 `build-native/bin/Pixel3D.exe`입니다.
MP2MM을 다시 패키징하려면 `install_mp2mm.bat`를 실행하세요. Python 3.13과 의존성이 필요합니다.
새 패키지는 `release/Pixel3D/mp2mm/`에 설치되며 이전 패키지는 `_archive/builds/`에 보관됩니다.
이후 CMake를 다시 구성하면 개발 실행판에도 복사됩니다. 의존성은 `mp2mm-requirements.txt`에 있습니다.

~~~powershell
$env:PYTHONPATH = "$PWD/mp2mm-src/src"
$env:PATH = "$PWD/mp2mm-env-313/Library/bin;$env:PATH"
./mp2mm-env-313/python.exe -m unittest discover -s tests -v
~~~

소스 실행 시에는 `MP2MM_PYTHON`에 의존성이 설치된 Python 실행 파일 경로를 지정할 수 있습니다.
기존 모델 JSON과 재질 사이드카 형식은 호환성을 위해 유지합니다. 이전 이름이 포함된 내부 데이터 키와 개발 환경 경로도 기존 파일을 읽을 수 있도록 유지합니다.
상표 등록 가능성과 도메인 사용 권리는 별도 확인이 필요합니다.

이전 명칭의 상표 조사 기록은 [과거 조사](docs/trademark-screening.md)에 보관했습니다.
