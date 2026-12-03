# 모델·Rig·EXR

현재 B 연결 계약을 기능별로 정리한다. 후속 보완·지원 한계는 [현재 지원 범위](../현재_지원_범위.md)를 따른다. 과거 검사 결과는 당시 범위로만 해석한다.

## 기준 모델 가져오기

OBJ·FBX를 오른손 좌표계·Y-up·미터 단위로 읽는다. UV·법선·접선·재질 슬롯과 원본 bytes·지문을 보존한다.
잘못된 입력은 거부하며 기존 모델을 교체하지 않는다. JSON·ufbx·glm의 소스·라이선스·지문을 함께 둔다.
Rig 데이터 검증은 importer의 의존성이다. 본 편집과 EXR 표시는 별도 연결 대상이다.


## 기준 Rig·EXR 지원 경로

- 원본 Web UI와 Skin/Armature 문서·본 편집 계약을 유지한다.
- FBX 바이트는 Native Worker에서도 가져와 Rig descriptor를 검증한다.
- Native가 지원하지 않는 모델도 기존 Web 입력·편집 경로를 차단하지 않는다.
- Native 본 이름과 원본 skeleton이 일대일로 대응하는 Finder는 C++ pose·GPU skinning Preview를 사용한다.
- 대응하지 않는 Rig와 Scene의 기존 Rig 편집 표시는 기준 Web 경로를 유지한다.
- C++ Rig Preview는 잘못된 pose를 거부하고 경기 상태를 변경하지 않는다.
- EXR은 Native와 원본 표시 Worker에서 병렬 처리하고 source hash·크기를 대조한다.
- Native는 같은 디코딩 결과를 보관해 Scene Play의 Skybox GPU 준비에 재사용한다.
- 원본 Web 에디터는 기존 HDRI 표시 캐시를 유지하며 저장 자산의 원본 EXR 바이트를 보존한다.
- 가져오기 32 MiB·결과 64 MiB 및 기존 JSON/GPU 예산을 검사한다.
- 취소·문서 변경·실패 결과는 기존 문서와 경기에 적용하지 않는다.
- 작은 실제 FBX에서 Native GPU 본 변형의 픽셀 차이와 PIZ EXR 가져오기·Skybox·잘린 입력 거부를 확인했다.
- 예제 파일과 라이선스만 패키지 자원에 두며 검사 출력은 업로드하지 않는다.
