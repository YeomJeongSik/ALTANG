# Graph·GLSL·독립 Preview

- 원본 Graph/노드/재질/Finder UI를 유지한다.
- 기준 Unlit Graph를 원본 GraphCompiler로 GLSL330에 변환하고 실제 OpenGL 프로그램을 링크한다.
- Surface ABI와 파라미터 reflection을 검증한 뒤 재질 준비를 승인한다.
- 기준 PBR Graph는 원본 고정 프로필과 대조한다. 지원 밖 Graph는 명시적으로 거부한다.
- Scene 연결 슬롯에도 승인된 Unlit 프로그램을 사용한다.
- Finder와 독립 Preview는 별도 RenderTarget을 사용하며 경기의 렌더 타깃을 교체하지 않는다.
- 미지원 효과·프로필의 Preview는 기존 Web 경로를 유지한다.
- 컴파일·자원 준비 실패 시 기존 재질·경기를 유지한다.
- 실제 UI에서 Graph 검증, Unlit Finder/독립 Preview, PBR Preview와 잘못된 Graph 거부를 확인했다.
- 확인 출력과 빌드 파일은 업로드하지 않는다.
