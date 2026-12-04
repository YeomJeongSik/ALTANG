# Web·UI·전투·연결

현재 B 연결 계약을 기능별로 정리한다. 후속 보완·지원 한계는 [현재 지원 범위](../현재_지원_범위.md)를 따른다. 과거 검사 결과는 당시 범위로만 해석한다.

## Web 플레이 화면 연결

WebView2에서 원본 플레이·설정·HUD·Scene·재질·노드 UI를 표시한다. 기획 페이지와 문서용 탐색 화면은 숨긴다.
첫 화면 준비 후 창을 표시하며 기본 client 비율은 16:9다. 실행 자원은 EXE 옆 resources에서 읽고 WebView2 Runtime을 사용한다.
원본 prototype은 빌드 입력으로 보존한다. 실행 시에는 생성된 HTML·JS·CSS를 사용한다.
C++ 상태를 Web UI에서 읽고 발사·진행 명령을 게임 서비스에 전달한다. Native OpenGL 전장은 확정 Snapshot을 표시한다.


## 입력 연결

키의 눌림·반복·해제와 포커스를 추적하며 텍스트·IME·대화상자·편집 제스처를 우선한다. 2D 여백과 3D 전장 투영을 논리 좌표로 변환한다.
조준·발사·취소·정지·재개 입력은 세대와 명령 ID를 붙여 전달한다. 중복 ID는 재등록하지 않고 다른 내용의 재사용과 오래된 세대는 거부한다.
GameInput의 큐 접수와 게임 판정 수락은 구별한다. 앱의 take()로 받은 명령은 게임 서비스에서 실행하고 다음 상태로 응답한다.
알까기 마우스 조준은 Raw Input과 대체 포인터 경로 모두 X 변화량만 사용한다. Y 변화량은 조준에 반영하지 않는다.
게이지와 조준 범위는 Native의 턴별 게이지를 표시한다. 발사는 마지막 표시 Snapshot의 revision을 보내고 Host가 보관한 힘으로 기존 launchStone을 호출한다.
세대·행동 돌·라운드·행동 순서가 달라진 발사는 적용하지 않는다. 확정 타점은 발사 후 표시 기간에 유지하고 다음 행동에서 초기화한다.


## 전투 상태 표시

게임 상태의 돌 ID·위치·반경·HP와 현재 팀·행동 돌·조준 정보를 표시한다. 같은 세대의 객체를 유지하며 이전 revision의 상태는 거부한다.
돌의 초기 HP와 최대 HP를 보존하고, 상태가 달라졌을 때만 새 revision을 발행한다. 새 경기에서는 이전 표시 캐시를 비운다.
Native 카메라 행렬로 원본 HUD의 체력·턴·조준 기하와 텍스트를 같은 화면에 합성한다. 새 상태가 오면 2D·3D 표시 캐시를 갱신한다.
BattleHud는 게임 서비스에서 전달할 표시 정보다. 입력 큐와 표시 계층이 게임 판정이나 물리를 대신 실행하지 않는다.


## 초기 연결의 검증 이력

2026-11-28 · B · `dev_jjh`. PublishRule 13단계 main 병합 전 인계다.

- 시작 main: `2db1beba714b1a7059a5f5aa6b7affb423479b63`.
- 연결 검증 A: `c1eec0f1a28e1611c170e35afafb03d1b73c7609`.
- [Application.cpp](../../app/Application.cpp)에서 실제 `startFirstBattle()`을 호출하고 돌 ID·팀·좌표·HP와 첫 턴을 읽어 콘솔에 출력한다.
- 배치는 A의 11b 검사와 같은 P(1,2)/10·P(3,4)/20·P(5,6)/30·E(7,8)/40, 적 선공이다. 게임 확정 기본값이 아닌 연결 확인용 입력이다.
- 초기화가 거부되면 예외로 실행 실패를 알린다. 임의의 상태로 성공을 대신하지 않는다.
- [app/CMakeLists.txt](../../app/CMakeLists.txt)는 실제 `altang_game` 타깃이 있으면 연결하고 `ALTANG_HAS_GAME=1`로 앱을 빌드한다.
- A 미병합 B 단독에서는 게임 미연결을 명시하고 기존 007 GL 실행 틀을 유지한다. 이 결과를 A 연결 성공으로 세지 않는다.
- A 원문을 B 소스로 복사하거나 원격 A 이력·작성자를 재작성하지 않았다.

### 관련 최소 검사

- B 단독 Debug 구성·빌드, 숨김 GL `native_window_smoke` 1/1 Pass.
- 고정 A tree에 B의 앱 변경 두 파일만 덮은 별도 소스 합성본에서 Debug 구성·빌드, 초기 상태 재현과 숨김 GL 2/2 Pass.
- 합성본은 Git 병합 커밋이나 브랜치를 만들지 않는다. 실제 main의 병합 결과와 구별한다.
- 앱 출력에서 적 첫 턴·돌 4개와 각 ID·팀·좌표·HP를 확인했다. 두 GL 검사 모두 3프레임과 framebuffer 색을 확인했다.
- Computer-Use·가시 화면/실제 입력·후속 전투·Web UI·전체 인수는 실행하지 않았다.



## 보상 UI와 Native 연결

- 기준: 24단계 병합 `d2c81f3`, A의 25단계 `0da647d`, Project-ALTANG 원본 플레이 UI.
- A 커밋은 그대로 사용하며 B는 게임 규칙을 수정하지 않는다.
- 원본 카드·돌 대상 두 번 클릭, 선택 확정, 다음 스테이지 버튼을 사용한다.
- 보상 추첨·성장 계산·다음 전장 생성은 A의 confirmBattleReward·advanceBattleStage에 맡긴다.
- Web에서는 Native가 보낸 카드·유효 대상·성장·돌 목록과 승인 결과만 표시한다.

### 상태 전달

- 기존 snapshot의 generation·revision·units·phase와 함께 progression을 보낸다.
- progression: stage, rewardSide, choices, rewardSelected, rewardKey, teams, nativeView.rewards.
- 카드 형식: key, kind, grade, detail. nativeView.rewards는 카드별 {key, targets:[{id}]}이다.
- units에는 실제 HP·최대 HP·기본 HP·기본 저항·밀치기·우선순위·속성을 포함한다.
- teams에는 실제 성장값·속성 단계·액티브 충전량을 원본 UI 형식으로 투영한다.
- 표시 형식만 변환하며 Web에서 성장 수치나 판정을 계산하지 않는다.
- 잘못된 응답은 화면에 일부 적용하지 않고 거부한다.

### 명령 전달

- op: progress-command, kind: ConfirmReward, payload: {key, targetId}.
- op: progress-command, kind: NextStage, payload: {}.
- 두 요청 모두 expected: {generation, revision}을 보낸다.
- Host는 현재 문맥과 일치할 때만 A API를 호출한다. API의 expectedStage에는 현재 스테이지를 전달한다.
- 응답은 최신 snapshot과 boolean accepted, 거부 시 reason이다.
- 승인된 선택은 revision을 증가시키며, 선택 카드 키는 Host가 표시용으로 보존한다.
- 스테이지 교체는 generation을 증가시키고 입력 큐·키 상태·시간 누적·UI 선택 후보를 초기화한다.
- 실패·중복·오래된 요청은 기존 상태를 유지한다.
- progression이 없는 구버전 응답에는 보상 진행을 비활성화하고 라운드 재시작을 제공한다.

### 확인 범위

기존 숨김 WebView2 검사에서 실제 전투 승리, 원본 카드 선택, 대상 선택, 보상 1회 확정,
잘못된 대상·이전 응답 거부, 다음 전장의 생존 돌·성장·새 적 표시를 확인한다.
속성 효과·보스 규칙은 A가 제공하고 B는 확정 결과를 표시한다.
검사 출력·빌드 파일은 커밋하지 않는다.
