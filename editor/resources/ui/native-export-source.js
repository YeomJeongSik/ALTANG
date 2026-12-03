'use strict';
const NativeExportSource={
  pending:null,
  load(){
    if(!this.pending)this.pending=fetch('native-export-source.json').then(response=>{
      if(!response.ok)throw Error('HTML 내보내기 원본을 읽을 수 없습니다. 실행 패키지 resources를 확인하세요.');
      return response.text();
    }).catch(error=>{this.pending=null;throw error;});
    return this.pending;
  }
};
