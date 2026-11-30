# 039h Scene·사용자 재질 Native 2D 보완

- 기준: 039g `dd218b1`, 2026-11-30. Web UI와 A 코드 및 PublishRule.md 원본을 보존했음.
- 범위는 알까기 플레이의 Native 2D 표시와 관련 B 서비스임. Scene 편집 UI를 C++로 대체하지 않았음.

## 표시와 선택

- Scene에 연결한 돌·전장, 향상 외형과 사용자 재질을 Native 2D에 연결했음. 연결이 있다는 이유만으로 전체 Canvas 경로로 돌리지 않음.
- 기본 전장 배경, Native 메시·재질, 기존 2D 효과·HP 링·조준·텍스트 순서로 합성함. 교체한 돌의 기본 몸체와 그림자를 중복 표시하지 않음.
- 연결 메시의 SRT·팀/번호·슬롯·High/Medium LOD 및 재질을 기존 외형 정의에서 읽음. 판정 반경·좌표는 A 상태를 그대로 사용함.
- Native가 실제 표시한 돌 행렬·LOD를 2D 선택에 공유함. 섞여 표시되는 기본 돌은 기존 Canvas 그리기 순서에 맞춰 선택함.
- Native 2D 응답의 전투 Snapshot을 Web 상태에 반영해 HUD와 표시 세대를 맞춤. 오래된 generation의 렌더 요청은 거부함.
- 2D의 공면 도형은 원래 그리기 순서를 유지하고 불필요한 삼각형 거리 정렬을 생략함. 기존 3D 효과 정렬은 유지함.
- 안티앨리어싱·텍스처 품질·LOD 설정을 2D 메시 경로에 전달함. 2D 조명에는 Scene의 확정 조명을 사용하고 그림자는 기존 2D 정책대로 끔.

## 사용자 Surface 재질

- 에디터의 확정된 `surface-1` portable Graph·Code에서 GL330 결과물을 생성해 Native에 전달함.
- Master·인스턴스·Runtime의 현재 값과 registry를 사용함. Built-in ID만 허용하던 제한을 사용자 Surface에 확장함.
- Scalar·Integer·Boolean·Vector2/3/4·Color·Matrix·Texture2D·Normal 값을 형식별로 검증하고 업로드함.
- Integer는 float를 거치지 않고 GLint로 보존함. 텍스처·Sampler·Normal 역할과 유효한 이미지 참조를 검사함.
- 실제 드라이버 반사에서 attribute·frame uniform·동적 parameter의 이름/형식/배열 길이를 검사함. 등록하지 않은 uniform을 임의로 허용하지 않음.
- Opaque·Mask·Blend와 alpha cutoff·양면 설정을 전달함. Surface당 텍스처는 최대 15개이며 shadow slot을 따로 유지함.
- 프로그램은 소스·parameter ABI 지문으로 재사용하며 만료된 캐시를 정리함. 값만 바뀌면 같은 프로그램에 새 uniform을 전달함.
- 새 자원 검증 실패 시 기존 확정 외형을 교체하지 않음. 2D 실패 시 경고와 기본 Canvas 대체 표시를 유지하며 같은 실패의 반복 컴파일을 막음.
- 문서·재질·입력 세대 변경 또는 그래픽 복구 후 다시 준비함. Code의 정점 변위·알파별 픽셀 선택은 기존처럼 기본 CPU 메시 선택 범위임.

## 나머지 B 경계

- Web fallback atlas를 안정된 추가 슬롯 방식으로 바꾸고, 같은 크기의 새 라벨은 영향을 받은 행만 `texSubImage2D`로 갱신함.
- atlas가 커지거나 Context·폰트 상태가 바뀌면 전체를 다시 만듦. 변경 없는 라벨은 업로드하지 않고 기존 UV를 유지함.
- 039g의 문서 섹션·이미지 참조, Texture 재사용, Rig 지연 CPU 변형 및 UI 갱신 제한을 유지함.
- 첫 자원 전송·변경 문서의 직렬화/검증·Native readback·최종 Canvas/WebGL 제출에는 비용이 남음. 제거 완료나 무복사 전송으로 표현하지 않음.
- Web 전용 재질, 별도 WE-FX1 사용자 효과, API 밖 표현은 기존 Web 경로를 유지함. 유효한 portable Surface의 Native 2D 지원과 구분함.
- [A API 연결 잔여](A_API_연결_잔여.md)에 모드·피해 집계·상세 로그의 입력/출력 계약과 완료 조건을 별도로 정리했음.

- 한글 `/showIncludes` 접두어의 잘못된 감지로 헤더 변경이 빠지는 Ninja 증분 빌드 문제를 수정함. 설치된 영문/한글 C/C++ 메시지 언어와 UTF-8 출력 및 Ninja 접두어를 맞추고 기존 compiler launcher를 보존함.

## 최소 확인과 패키지

- Release 빌드와 생성 UI/JS 문법·고정 내보내기 원본 일치 검사를 수행함.
- 실제 에디터의 사용자 Graph·Code GL330 생성과 Scene/사용자 재질의 Native 2D 선택·실패 대체를 확인함.
- Web atlas의 안정 UV·부분 업로드·변경 없음·Context 재생성을 작은 계약 검사로 확인함.
- 숨긴 OpenGL에서 사용자 색상·PBR·텍스처·정수값, 실제 Scene 메시 이동과 전장 합성을 확인함. 잘못된 ABI 거부·기존 자원 유지와 그래픽 복구도 확인함.
- 변경한 공통 렌더러의 기존 3D baseline 검사도 통과함. 검증 스크립트·로그·fixture·캐시는 제품 커밋에 포함하지 않음.
- `ALTANG-039h-win-x64.zip`은 제품 저장소 밖 `../stage039h/package/`에 생성함. 최종 커밋·실행 파일·UI·예제·라이선스를 manifest로 연결함.
- Computer-Use·실사용 화면 인수·전체 r12 실행 비교·사용자 대형 장면 FPS/GPU 시간 계측은 수행하지 않음.
