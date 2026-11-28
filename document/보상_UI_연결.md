# 보상 UI와 Native 연결

- 기준: 24단계 병합 `d2c81f3`, A의 25단계 `0da647d`, Project-ALTANG 원본 플레이 UI.
- A 커밋은 그대로 사용하며 B는 게임 규칙을 수정하지 않는다.
- 원본 카드·돌 대상 두 번 클릭, 선택 확정, 다음 스테이지 버튼을 사용한다.
- 보상 추첨·성장 계산·다음 전장 생성은 A의 confirmBattleReward·advanceBattleStage에 맡긴다.
- Web에서는 Native가 보낸 카드·유효 대상·성장·돌 목록과 승인 결과만 표시한다.

## 상태 전달

- 기존 snapshot의 generation·revision·units·phase와 함께 progression을 보낸다.
- progression: stage, rewardSide, choices, rewardSelected, rewardKey, teams, nativeView.rewards.
- 카드 형식: key, kind, grade, detail. nativeView.rewards는 카드별 {key, targets:[{id}]}이다.
- units에는 실제 HP·최대 HP·기본 HP·기본 저항·밀치기·우선순위·속성을 포함한다.
- teams에는 실제 성장값·속성 단계·액티브 충전량을 원본 UI 형식으로 투영한다.
- 표시 형식만 변환하며 Web에서 성장 수치나 판정을 계산하지 않는다.
- 잘못된 응답은 화면에 일부 적용하지 않고 거부한다.

## 명령 전달

- op: progress-command, kind: ConfirmReward, payload: {key, targetId}.
- op: progress-command, kind: NextStage, payload: {}.
- 두 요청 모두 expected: {generation, revision}을 보낸다.
- Host는 현재 문맥과 일치할 때만 A API를 호출한다. API의 expectedStage에는 현재 스테이지를 전달한다.
- 응답은 최신 snapshot과 boolean accepted, 거부 시 reason이다.
- 승인된 선택은 revision을 증가시키며, 선택 카드 키는 Host가 표시용으로 보존한다.
- 스테이지 교체는 generation을 증가시키고 입력 큐·키 상태·시간 누적·UI 선택 후보를 초기화한다.
- 실패·중복·오래된 요청은 기존 상태를 유지한다.
- progression이 없는 구버전 응답에는 보상 진행을 비활성화하고 라운드 재시작을 제공한다.

## 확인 범위

기존 숨김 WebView2 검사에서 실제 전투 승리, 원본 카드 선택, 대상 선택, 보상 1회 확정,
잘못된 대상·이전 응답 거부, 다음 전장의 생존 돌·성장·새 적 표시를 확인한다.
28단계 main 병합은 수행하지 않는다. A의 26단계 속성 효과·보스 진행은 별도 담당 범위다.
검사 출력·빌드 파일은 커밋하지 않는다.
