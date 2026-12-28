
static HRESULT spatial(IMMDevice *dev,int run){
 HRESULT hr=S_OK;
 ISpatialAudioClient *sc=NULL;
 ISpatialAudioObjectRenderStream *stream=NULL;
 ISpatialAudioObject *obj[12]={0};
 IAudioFormatEnumerator *formats=NULL;
 WAVEFORMATEX *fmt=NULL;
 HANDLE events[]={quit,NULL};
 UINT32 count=0;int started=0,announced=0;
 TRY(IMMDevice_Activate(dev,&IID_ISpatialAudioClient,CLSCTX_ALL,NULL,(void**)&sc));
 TRY(ISpatialAudioClient_GetMaxDynamicObjectCount(sc,&count));
 if(!count){hr=HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);goto end;}
 AudioObjectType mask=AudioObjectType_None;
 ISpatialAudioClient_GetNativeStaticObjectTypeMask(sc,&mask);
 AudioObjectType lfe=mask&AudioObjectType_LowFrequency;
 unsigned needed=lfe?11:12;
 if(count<needed){hr=E_FAIL;goto end;}
 TRY(ISpatialAudioClient_GetSupportedAudioObjectFormatEnumerator(sc,&formats));
 TRY(IAudioFormatEnumerator_GetCount(formats,&count));
 for(UINT32 i=0;i<count;i++){
  TRY(IAudioFormatEnumerator_GetFormat(formats,i,&fmt));
  if(fmt->nChannels==1&&fmt->nSamplesPerSec==48000&&fmt->wBitsPerSample==32&&fmt->nBlockAlign==4&&
    (fmt->wFormatTag==3||(fmt->wFormatTag==0xfffe&&fmt->cbSize>=22&&((WAVEFORMATEXTENSIBLE*)fmt)->SubFormat.Data1==3)))break;
  CoTaskMemFree(fmt);fmt=NULL;
 }
 if(!fmt){hr=AUDCLNT_E_UNSUPPORTED_FORMAT;goto end;}
 if(!run)goto end;
 events[1]=CreateEvent(NULL,FALSE,FALSE,NULL);
 if(!events[1]){hr=HRESULT_FROM_WIN32(GetLastError());goto end;}
 SpatialAudioObjectRenderStreamActivationParams p={fmt,lfe,needed,needed,AudioCategory_Media,events[1],NULL};
 PROPVARIANT pv={0};pv.vt=VT_BLOB;pv.blob.cbSize=sizeof p;pv.blob.pBlobData=(BYTE*)&p;
 TRY(ISpatialAudioClient_ActivateSpatialAudioStream(sc,&pv,&IID_ISpatialAudioObjectRenderStream,(void**)&stream));
 TRY(ISpatialAudioObjectRenderStream_Start(stream));started=1;
 while(wantW){
  DWORD w=WaitForMultipleObjects(2,events,FALSE,2500);
  if(w==WAIT_OBJECT_0)break;
  if(w!=WAIT_OBJECT_0+1){hr=HRESULT_FROM_WIN32(w==WAIT_TIMEOUT?ERROR_TIMEOUT:GetLastError());break;}
  UINT32 freeObjects=0,n=0,bytes=0;BYTE *data=NULL;
  TRY(ISpatialAudioObjectRenderStream_BeginUpdatingAudioObjects(stream,&freeObjects,&n));
  if(n){
   float *buffers[12]={0};
   for(int j=0;j<12;j++){
    AudioObjectType type=(j==9 && lfe)?lfe:AudioObjectType_Dynamic;
    if(!obj[j])hr=ISpatialAudioObjectRenderStream_ActivateSpatialAudioObject(stream,type,&obj[j]);
    if(FAILED(hr))break;
    hr=ISpatialAudioObject_GetBuffer(obj[j],&data,&bytes);
    if(FAILED(hr)||!data||bytes/4!=n){hr=E_FAIL;break;}
    buffers[j]=(float*)data;memset(data,0,bytes);
    hr=ISpatialAudioObject_SetVolume(obj[j],1.f);
    if(FAILED(hr))break;
   }
   if(SUCCEEDED(hr)){
    processBlock(NULL,buffers,n);
    for(int j=0;j<12;j++){
     if(j==9 && lfe)continue;
     Point3 pos=j<8?(Point3){xy[j][0],j>=4,xy[j][1]}:
       j==8?moving:j==9?(Point3){0,0,-1}:(Point3){j==10?1:-1,0,-1};
     hr=ISpatialAudioObject_SetPosition(obj[j],pos.x,pos.y,-pos.z);
     if(FAILED(hr))break;
    }
   }
  }
  HRESULT done=ISpatialAudioObjectRenderStream_EndUpdatingAudioObjects(stream);
  if(FAILED(hr))break;
  if(FAILED(done)){hr=done;break;}
  if(n&&!announced){InterlockedExchange(&activeW,1);InterlockedExchange(&online,1);announced=1;}
 }
 end:
 if(started)ISpatialAudioObjectRenderStream_Stop(stream);
 for(int i=0;i<12;i++)if(obj[i])ISpatialAudioObject_Release(obj[i]);
 if(stream)ISpatialAudioObjectRenderStream_Release(stream);
 if(events[1])CloseHandle(events[1]);
 if(fmt)CoTaskMemFree(fmt);
 if(formats)IAudioFormatEnumerator_Release(formats);
 if(sc)ISpatialAudioClient_Release(sc);
 return hr;
}
