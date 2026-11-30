# 039c IO 상태·FBX fallback·Rig Preview 보완

- 기준: [039b](039b_저장_입력_SFX_보완.md), B 담당 앱·가져오기·렌더·Web 연결 코드.
- Host가 IO 시작 전 실제 경기 상태와 작업 ID·경기 세대를 보관한다. 대기 중인 에디터 Pause도 보존한다.
- 시작과 종료 시 모두 일반 플레이가 활성이고 같은 경기일 때만 재개한다. Scene·설정·숨김·명시 Pause에서는 재개하지 않는다.
- 다른 작업 ID, 이미 끝난 요청, 다른 경기 세대는 기존 IO의 재개 권한을 갖지 않는다.
- 문서 교체 성공 시 이전 경기의 재개 권한을 폐기하고 전투·효과·Scene 연결을 초기화한다.
- 취소·실패 뒤 남은 IO 결과를 정리한다. Worker 종료 대기는 비동기로 처리하며 완료 전에는 입력·효과 정지를 유지한다.
- IO 종료 시 같은 revision의 Host Snapshot도 다시 적용해 취소 과정에서 바뀐 JS의 paused 값을 실제 상태와 맞춘다.
- 문서 교체 시 진행 중인 Native 가져오기와 이전 모델·환경·Preview 캐시를 정리한다. 늦게 끝난 가져오기는 새 문서에 등록하지 않는다.

## FBX·EXR

- Source Worker가 정식 문서 생성과 완료를 담당한다. 선택적 Native Preview의 시작 실패·실패·지연이 FBX 등록을 막지 않는다.
- Source 실패·사용자 취소 시 선택적 Native 작업도 취소한다. 같은 문서의 등록 revision 변경은 허용하되 문서 교체는 거부한다.
- EXR은 진행 중인 선택적 FBX 준비를 취소하고 정리를 약 2초까지 기다린다. 다른 필수 작업의 BUSY·디코드 오류는 그대로 전달한다.
- 기다리는 경우 Native용 입력을 별도로 보존해 Source Worker의 ArrayBuffer transfer 이후에도 재시도할 수 있게 한다.
- EXR의 Source 자산 생성과 Native 해시·크기 대조는 유지한다.

## Rig 식별·카메라·재질

- 원본 SHA와 실제 Source 가져오기의 skeleton·skin·mesh ID 및 payload 지문으로 Native 후보를 연결한다.
- 본 이름·개수뿐 아니라 부모 관계·rest/bind 행렬을 대조한다. 수정한 geometry나 다른 FBX를 같은 본 이름만으로 선택하지 않는다.
- Native Finder 경로는 전체 형상이 일치하는 단일 Skin·기본 재질 프로필에 적용한다.
- 복합 Rig·일부 모델 선택·추가 Scene 요소·지원하지 않는 변형/재질은 기존 Web GPU Preview로 표시한다. Native 모델 만료·요청 실패도 Web으로 전환한다.
- 원본 position·Euler 조합을 변환 행렬로 전달한다. 기존 Native translation/rotation/scale 요청도 계속 지원한다.
- 카메라 거리·target·near/far·FOV·배경과 객체 변환을 전달한다. 슬롯별 Unlit/PBR 재질·텍스처·양면 설정을 반영한다.
- Native에서 거부한 재질은 Web 컴파일로 검증한다. Web에서도 유효하지 않은 셰이더는 계속 거부한다.
- Preview 종료·문서 교체 시 Native Rig GPU 자원을 해제한다. 다른 owner의 Preview는 종료하지 않는다.

## 확인 범위

- Windows x64 Release 빌드와 UI 생성·JS 문법 검사 통과.
- Node 모의 검사: IO 활성 상태·문서 교체·정리 대기·Pause 유지, FBX 시작 실패·지연·취소·늦은 결과, EXR 우선 처리·transfer 후 입력 보존 통과.
- Rig 모의 검사: 원본·mesh·bind 불일치, 카메라·재질·pose 전달, Native 만료 시 Web 전환 통과. 재질 fallback 후 Web 검증 유지도 확인했다.
- 실제 FBX fixture를 쓴 C++ 검사: 정확한 pose 행렬·기존 SRT, IO 작업 ID·세대·재개 권한·취소 결과 보존 통과.
- 039b의 저장 5개·대표 입력 13개 검사도 유지했다. 검증 스크립트·로그·빌드는 저장소에 포함하지 않는다.
- PublishRule.md 원본·Web UI·A의 game/ 코드·원본 prototype은 보존한다.
- Computer-Use·실기 화면·실제 파일 대화상자·GPU 픽셀 동등성 검사는 수행하지 않았다.
