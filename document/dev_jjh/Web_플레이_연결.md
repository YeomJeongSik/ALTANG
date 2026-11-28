# Web 플레이 화면 연결

WebView2에서 원본 플레이·설정·HUD·Scene·재질·노드 UI를 표시한다. 기획 페이지와 문서용 탐색 화면은 숨긴다.
첫 화면 준비 후 창을 표시하며 기본 client 비율은 16:9다. 실행 자원은 EXE 옆 resources에서 읽고 WebView2 Runtime을 사용한다.
원본 prototype은 빌드 입력으로 보존한다. 실행 시에는 생성된 HTML·JS·CSS를 사용한다.
C++ 초기 상태를 Web UI에서 읽고, 표시 명령을 C++ OpenGL 전장으로 전달한다. 기준 전장은 정적인 미리보기이며 발사·진행 명령의 게임 서비스 연결은 후속 전투 단계에 해당한다.
