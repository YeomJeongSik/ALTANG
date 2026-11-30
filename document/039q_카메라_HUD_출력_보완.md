# 039q 카메라·HUD·출력 보완

- 039p `a773a69`의 카메라 완료 점프·HUD LOD·진단 표시와 출력 비용을 보완했음.
- PublishRule 원본·A game/·고정 prototype·Web UI 디자인과 구성을 보존했음.

## 구현

1. 카메라: TAB 전환은 기존 카메라의 최종 목표 자세를 고정하도록 했음. 중간 보간 자세를 종료점으로 캡처하지 않도록 했음.
2. 완료 연결: 고정한 카메라 상태도 함께 유지해 전환 마지막 프레임과 다음 일반 카메라를 연결했음. 상태·viewport·FOV·카메라 높이 설정 변경 시 재시작과 기존 Esc·reduced 정책을 유지했음.
3. HUD LOD: 표시 크기와 Web framebuffer 소유 여부를 분리했음. Native에서 Web target 없이 화면 지름·LOD를 계산하고 Preview·Scene·Web fallback은 각 target을 사용하도록 했음.
4. 진단: Native 표시의 정점·폴리곤·draw call·버퍼 크기와 LOD를 같은 renderer에서 읽도록 했음. Native 3D를 2D로 표시하던 경로를 보완했음.
5. GL 상태: 첫 사용·context 세대 변경 때 상태를 읽고 이후 관련 GL 쓰기·자원 삭제를 추적했음. 반복 복사에서 동기 getParameter를 제거하고 Web/Native 사이 상태 복원을 유지했음.
6. 출력 검사: framebuffer 크기·attachment 변경 때 완전성을 검사했음. GL 오류는 변경 시와 최대 1초 간격으로 확인하도록 했음. 검은 화면을 방지한 기본 출력 버퍼 초기화는 유지했음.
7. HUD 계산: Native 전투에서는 조준·HP/상태·라벨만 생성하도록 했음. 표시하지 않는 Web 파티클·바닥 효과·투명 삼각형 정렬을 생략하고 원래 Web fallback의 전체 효과를 유지했음.
8. 계측: 현재 표시의 새 렌더/캐시 재사용·전송/업로드 바이트·결과 나이·상태 준비·HUD 생성/제출 시간을 구분했음. Native 마지막 렌더의 RPC·readback과 현재 표시 비용을 구분해 설명했음.

## 최소 확인

- Release 빌드와 기존 집중 Web UI 검사를 통과했음.
- Native의 실제 physics/prepare Snapshot 경계에서 카메라 완료 전후 위치 차이가 6.262904에서 0으로 바뀌었음. 제어한 프레임 갱신으로 비교한 값임.
- Web target 없이 유한한 HUD 지름과 Medium LOD를 확인했음. Native 디버그의 draw 수치·버퍼 표기도 확인했음.
- 첫·후속·완료 출력의 각 4,103개 표본에서 검은 표본은 0이었음. 기존 Esc·reduced·합성 커서·Native/Web 카메라 검사도 통과했음.
- Native 반복 draw의 getParameter 호출 0회와 캐시 프레임의 전송·업로드 0B를 확인했음.
- 임의 clear 색·mask·scissor·unpack·활성 texture 상태를 적용하고 실제 GL 상태와 추적 상태의 일치를 확인했음. Preview 왕복과 context 세대 변경 초기화도 확인했음.
- HUD 전용 결과의 status·aim·labels가 전체 생성 결과와 같고 파티클 정렬을 호출하지 않음을 확인했음.
- 기존 proof에 target 없는 HUD·진단과 전환 완료 연속성 검사를 추가했음. 별도 검사 코드·로그·실행 ZIP은 저장소 밖에 보관했음.

## 성능 해석과 남은 경계

- 짧은 격리 비교에서 기존 1,028.2ms draw의 주요 대기는 GL 상태 조회였음. 보완 후 같은 6프레임 draw는 1.4~11.2ms였고 getParameter 호출은 없었음.
- 이 수치는 숨김 호스트의 제한된 표본임. 평균 FPS·최악 지연 보장·일반 실행 개선율로 사용하지 않았음. 첫 준비·Preview 자원 생성 등 검사 구간 밖의 지연은 남음.
- 전체 RGBA readback·공유 버퍼 복사·Web 업로드는 유지했음. 1080p의 프레임당 7.91MiB와 CPU/GPU 동기 전송 비용은 별도 성능 경계임.
- Native GPU 시간은 C++ renderer의 과거 샘플임. Web HUD·업로드·합성·전체 GPU 사용률은 포함하지 않음. 캐시 프레임의 RPC/readback 수치는 마지막 Native 렌더값임.
- Computer-Use·실제 OS 커서/포인터 잠금·IME·장시간 성능·시각 인수는 수행하지 않았음. 합성 입력 확인을 실제 Windows 이벤트 전체 보장으로 설명하지 않음.

## 최신 지원 상태와 담당

| 항목 | 현재 기준 |
|---|---|
| 랜덤 배치·사용자 지정 우선순위 | 039m B 어댑터로 동작함. 정식 A API 통합은 별도 개선임. |
| Native 전투 GPU | 039p부터 비동기 측정함. Native Scene·Preview는 GPU 완료 시간 미측정임. |
| Native EXR | 폭 2048 제한 유지. 범위 밖은 Web 표시·GPU 예산 계약을 따름. |
| Rig·Skybox·runtime 등 복합 Scene | Native 정적 Scene 미지원 조합은 Web fallback 유지함. |
| 선택 | 실제 메시·행렬 경로 유지. 셰이더 변위·Opacity 픽셀 단위 선택은 지원하지 않음. |
| A API 필요 | 보스 즉시 시작·정확한 피해/OUT 귀속·전체 확정 사건 로그. [협의 목록](A_API_연결_잔여.md) |
| 신규 작업 | PublishRule 40a 파티클 제작은 A, 40b 재생 연결·40c 신규 재질은 B임. 41~44 최종 QA·제출은 별도 단계임. |

- 이전 039f/039j 대응표의 미지원·미측정 문구는 당시 기록임. 현재 지원 여부는 이 표와 후속 문서를 따름.
