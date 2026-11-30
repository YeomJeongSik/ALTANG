# Native 실행 모듈

- `player-web-20261127-r12`의 실제 실행 모듈을 재사용한다. 생산 커밋은 `3a6acb897d2fa51867ae0a1d422f2233cbbba1a9`다.
- EXR 검증 캐시, Rig 불변 자료 공유, 문서 검증 캐시와 Undo 준비를 유지한다.
- `materials.js`는 후보 생성 시 history publication을 미리 준비한다. 예전 Host 문서 프로토콜은 연결하지 않는다.
- `persistence.js`의 scaffold 크기는 생성기가 고정 prototype에서 다시 산정한다.
- `patch_runtime.py`가 실행 `<script>`에만 반영한다. 고정 원본과 HTML 내보내기 원본은 보존한다.
- 이 디렉토리는 생성 입력이다. 실행 패키지에는 생성 HTML만 포함한다.
