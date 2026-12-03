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
최신 최대화·전체화면, 프레임 주기·FPS 계측·2D Snapshot·TAB 300ms 보간·전송 비용 보완은 [039T 기록](document/039t_프레임_표시_전체화면_보완.md)을 따릅니다.
`altang_player.exe --startup-check`는 창을 표시하지 않고 실제 Web UI·Native 게임 초기화·OpenGL 첫 프레임을 확인한 뒤 종료합니다. 성공은 종료 코드 0이며 별도 proof 파일을 요구하지 않습니다.
실행 실패 시 일반 실행은 오류창을 표시하고, 최근 오류를 `%LOCALAPPDATA%\ALTANG\Logs\startup-error.log`에 UTF-8로 저장합니다. `LOCALAPPDATA`가 없으면 임시 폴더의 `ALTANG/Logs`를 사용합니다. 로그 저장 실패도 오류창에 표시합니다.
초기화 순서와 패키지 시작 검사는 [039k 기록](document/039k_시작_초기화_오류_보완.md)을 참고합니다.
메인 게임 뷰포트는 화면 크기와 전체화면 여부에 관계없이 사각형으로 표시합니다. 재질·노드·Finder 미리보기의 라운딩은 유지합니다. [039l 기록](document/039l_게임_뷰포트_라운딩_제거.md)을 참고합니다.
사용자 지정 우선순위와 돌 랜덤 배치는 [039m Native 연결](document/039m_우선순위_랜덤배치_Native_연결.md)을 따릅니다. 우선순위는 매 라운드 아군 목록에서 드래그 또는 위·아래 키로 교환하고 기존 순서 확정 버튼으로 진행합니다.
Scene 재진입의 셰이더 재사용·EXR 준비 분리·Rig 선행 준비와 Web UI 적재 정리는 [039n 기록](document/039n_에디터_재진입_자원_보완.md)을 따릅니다. 글꼴·Worker·HTML 내보내기 원본은 실행 패키지의 `resources/ui/` 파일을 함께 사용합니다.
2D 아군 턴의 커서 중앙 이동과 TAB 탑뷰·3D 카메라 전환은 [039o 기록](document/039o_턴_커서_TAB_카메라_전환.md)을 따릅니다.
TAB 후 검은 화면·커서 이동·전환 제어·카메라 동등성과 픽셀 재사용·Native GPU 계측 보완은 [039p 기록](document/039p_TAB_표시_입력_성능_보완.md)을 따릅니다.
최신 카메라 종료 연속성·HUD LOD·Native 진단 표시·출력 동기 조회 및 지원 범위는 [039q 기록](document/039q_카메라_HUD_출력_보완.md)을 따릅니다. 이전 단계의 대응표는 당시 상태를 기록하며, 랜덤 배치·사용자 지정 우선순위는 039m에서 지원하고 Native 전투 GPU 시간은 039p부터 측정합니다.
Preview 준비·픽셀 버퍼·메모리 표시와 2D·3D 전송 간격 보완은 [039R 기록](document/039r_Preview_전송_보완.md)을 따릅니다. Native Preview는 기존 캔버스를 사용하고 Web fallback target은 필요할 때 준비합니다.
HP·조준의 Native 깊이·색상 합성, 표시 상태 동기화, 전송 주기와 2D 제출 생략 및 TAB 300ms 전환은 [039S 기록](document/039s_HP_표시_전송_보완.md)을 따릅니다.

CPU 전용 구성은 그래픽 라이브러리 없이 게임 코드를 빌드하는 경로입니다. 007에서는 구성과 빌드 명령을 확인하고, 게임 구현 단계에서 CPU 타깃과 CTest를 등록합니다.

~~~powershell
cmake --preset cpu
cmake --build --preset cpu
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

최신 환경 수용 범위·Skybox·전투 fallback 조명·자원 수명·성능 표시와 지원 한계는 [039j 대응표](document/039j_환경_조명_자원_보완.md)를 따릅니다. 배치·선택·EXR/Rig·문서 확정·Native Scene의 이전 보완은 [039i 기록](document/039i_B_연결_성능_보완.md)에 있습니다. 이전 단계 문서의 잔여 목록은 해당 시점 기록입니다.

최신 Scene·사용자 Surface의 Native 2D 지원은 [039h 기록](document/039h_Scene_재질_Native2D_보완.md), 모드·피해 집계는 [A API 연결 잔여](document/A_API_연결_잔여.md)를 참고합니다.

039g의 복구·HUD·Rig·2D·전송 지원과 잔여 범위는 [039g 기록](document/039g_복구_HUD_Rig_전송_보완.md)을 참고합니다.

현재 Web UI와 Native 연결의 지원 범위는 [039f 대응표](document/039f_복구_모드_예제_39a_대응.md)를 참고합니다. 일반 게임은 쉬움·보통·어려움, 재질 실험은 아군 1~10개와 적군 2개를 지원합니다. 재질 실험에서 보관한 일반 전투로 돌아오면 일시정지 상태로 복원합니다.

그래픽 장애나 미적용 입력이 있을 때 프로젝트 저장은 검증된 문서와 입력 초안을 함께 보존합니다. 그래픽을 복구한 뒤 파일을 다시 열고 초안을 적용하거나 취소합니다. 진행 전투와 Undo 이력은 파일 저장 범위에 포함하지 않습니다.

실행 자원의 `examples/`에 [재질 편집 예제](native/resources/examples/native-editor-ui.altang)와 [Scene 알까기 연결 예제](native/resources/examples/scene-alkkagi-demo.altang)가 포함됩니다. 프로젝트 불러오기에서 선택합니다. 이 예제들은 r12 원본 바이트를 유지합니다.
