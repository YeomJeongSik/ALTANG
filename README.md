# ALTANG

C++20과 OpenGL 3.3 Core로 개발하는 알탕 프로젝트입니다.

## 빌드와 실행

Windows에서 Visual Studio의 C++ 데스크톱 개발 도구와 Windows SDK, CMake 3.28 이상, Ninja가 필요합니다.
Visual Studio에서는 ALTANG_proj/ALTANG_proj.slnx를 열고 Debug x64에서 F5로 실행합니다. 솔루션은 저장소 루트에 있는 CMake 프리셋으로 빌드합니다.
터미널을 사용할 때는 x64 Developer PowerShell에서 저장소 루트로 이동합니다.

~~~powershell
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
./out/debug/bin/Debug/altang_player.exe
~~~

Release 빌드는 위 명령의 프리셋을 release로 바꿉니다. 실행 파일은 out/release/bin/Release/altang_player.exe에 생성됩니다.
스모크 테스트는 숨겨진 OpenGL 창에서 3프레임을 그리고 중앙 픽셀 색을 확인합니다.

배포 ZIP은 전체를 압축 해제한 뒤 `altang_player.exe`를 실행합니다. EXE와 `resources/`, 런타임 DLL을 같은 폴더에 둡니다. Microsoft Edge WebView2 Runtime과 OpenGL 3.3 드라이버가 필요합니다.
`altang_player.exe --startup-check`는 창을 표시하지 않고 실제 Web UI·Native 게임 초기화·OpenGL 첫 프레임을 확인한 뒤 종료합니다. 성공은 종료 코드 0이며 별도 proof 파일을 요구하지 않습니다.
실행 실패 시 일반 실행은 오류창을 표시하고, 최근 오류를 `%LOCALAPPDATA%\ALTANG\Logs\startup-error.log`에 UTF-8로 저장합니다. `LOCALAPPDATA`가 없으면 임시 폴더의 `ALTANG/Logs`를 사용합니다. 로그 저장 실패도 오류창에 표시합니다.

CPU 전용 구성은 그래픽 라이브러리 없이 게임·모델 코드를 빌드하고 등록된 CPU 테스트를 실행합니다.

~~~powershell
cmake --preset cpu
cmake --build --preset cpu
ctest --test-dir out/cpu -C Debug --output-on-failure
~~~

| 경로 | 역할 |
|---|---|
| ALTANG_proj/ | Visual Studio 솔루션과 실행 진입점 |
| app/ | B 담당. 애플리케이션과 프레임 루프 |
| platform/ | B 담당. GLFW 창, 이벤트, 컨텍스트 관리 |
| render/ | B 담당. OpenGL 초기화와 화면 출력 |
| game/ | A 담당 게임 코드. B가 관리하는 CMakeLists.txt에서 A의 Alkkagi.cmake를 연결 |

그래픽 빌드를 처음 구성할 때 다음 배포 파일을 받습니다. 버전과 SHA-256은 [Dependencies.cmake](cmake/Dependencies.cmake)에 기록했습니다.

| 라이브러리 | 버전 | 원본 라이선스 |
|---|---|---|
| GLFW | 3.4 | [LICENSE.md](https://github.com/glfw/glfw/blob/3.4/LICENSE.md) |
| GLEW | 2.2.0 | [LICENSE.txt](https://github.com/nigels-com/glew/blob/glew-2.2.0/LICENSE.txt) |

A·B의 작업 경계와 게임 데이터는 [공통 개발 규격](document/공통_개발_규격.md)을 참고합니다.

그래픽 장애나 미적용 입력이 있을 때 프로젝트 저장은 검증된 문서와 입력 초안을 함께 보존합니다. 그래픽을 복구한 뒤 파일을 다시 열고 초안을 적용하거나 취소합니다. 진행 전투와 Undo 이력은 파일 저장 범위에 포함하지 않습니다.

실행 자원의 `examples/`에 [재질 편집 예제](editor/resources/examples/native-editor-ui.altang)와 [Scene 알까기 연결 예제](editor/resources/examples/scene-alkkagi-demo.altang)가 포함됩니다. 프로젝트 불러오기에서 선택합니다. 이 예제들은 r12 원본 바이트를 유지합니다.

## 지원 범위와 개발 문서

- [현재 지원 범위·성능 경계](document/현재_지원_범위.md)
- [변경·검증 이력](document/변경_검증_기록.md), [기준 실행본 비교 증거](document/기준_실행본_검증.md)
- [Web UI·전투](document/dev_jjh/Web_UI_전투_연결.md), [모델·Rig·EXR](document/dev_jjh/모델_Rig_EXR.md), [렌더·재질·효과](document/dev_jjh/렌더_재질_효과.md), [Scene·저장](document/dev_jjh/Scene_연결_저장.md)
- [A API 연결 잔여](document/A_API_연결_잔여.md)

### Web UI 생성 입력

- `player-web-20261127-r12`의 실제 실행 모듈을 재사용한다. 생산 커밋은 `3a6acb897d2fa51867ae0a1d422f2233cbbba1a9`다.
- EXR 검증 캐시, Rig 불변 자료 공유, 문서 검증 캐시와 Undo 준비를 유지한다.
- `materials.js`는 후보 생성 시 history publication을 미리 준비한다. 예전 Host 문서 프로토콜은 연결하지 않는다.
- `persistence.js`의 scaffold 크기는 생성기가 고정 prototype에서 다시 산정한다.
- `patch_runtime.py`가 실행 `<script>`에만 반영한다. 고정 원본과 HTML 내보내기 원본은 보존한다.
- `editor/resources/ui/modules/`는 생성 입력이다. 실행 패키지는 생성된 HTML·분리 자원을 사용하며 모듈 원본 폴더는 포함하지 않는다.

전체화면 입력·양방향 TAB·주사율 대응·고해상도 2D의 현재 계약은 [현재 지원 범위](document/현재_지원_범위.md)를 따릅니다. 소스는 `editor/`에 있으며 디렉토리 변경 후에는 새 빌드 경로에서 구성합니다. 기존 실행 자원의 `resources/`와 저장 파일 형식은 유지합니다.
