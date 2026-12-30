#pragma once
// Optional password-authenticated SSH client. Host SHA256 fingerprint is mandatory.
#ifndef CROWTERM_SSH
#define CROWTERM_SSH 0
#endif
#if CROWTERM_SSH
#include <libssh_esp32.h>
#include <libssh/libssh.h>
#endif
namespace crowSSH {
enum class State:uint8_t{Idle,Connecting,Connected,Failed,Closed};
struct Profile {char host[96],user[64],password[128],fingerprint[80];};
struct Line {char text[258];};
struct Output {char text[257];};
static Profile profile{};
static std::atomic<State> state{State::Idle};
static std::atomic<bool> startWanted{false},stopWanted{false};
static QueueHandle_t input=nullptr,output=nullptr;
static bool ready=false;
static void wipe(void *p,size_t n){volatile uint8_t *b=(volatile uint8_t*)p;while(n--)*b++=0;}
static bool fingerprintValid(const char *s){
  if(!s||strncmp(s,"SHA256:",7)||strlen(s)!=50)return false;
  for(s+=7;*s;++s)if(!((*s>='A'&&*s<='Z')||(*s>='a'&&*s<='z')||(*s>='0'&&*s<='9')||*s=='+'||*s=='/'))return false;
  return true;
}
static bool fieldValid(const char *s,size_t max){
  if(!s||!*s||strlen(s)>=max)return false;
  for(;*s;++s)if((unsigned char)*s<=32||(unsigned char)*s>=127)return false;
  return true;
}
static void publish(const char *t){
  if(!output)return;
  Output chunk{};snprintf(chunk.text,sizeof(chunk.text),"%s",t);
  if(xQueueSend(output,&chunk,0)!=pdPASS){Output trash{};xQueueReceive(output,&trash,0);xQueueSend(output,&chunk,0);}
}
#if CROWTERM_SSH
static bool verify(ssh_session s,const char *expected){
  ssh_key key=nullptr;unsigned char *hash=nullptr;size_t len=0;bool ok=false;
  if(ssh_get_server_publickey(s,&key)==SSH_OK&&ssh_get_publickey_hash(key,SSH_PUBLICKEY_HASH_SHA256,&hash,&len)==SSH_OK){
    char *fp=ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256,hash,len);
    ok=fp&&strcmp(fp,expected)==0;
    if(!ok)publish("SSH host key mismatch. Password NOT sent. Check server fingerprint.\n");
    if(fp)ssh_string_free_char(fp);
  }
  if(hash)ssh_clean_pubkey_hash(&hash);if(key)ssh_key_free(key);return ok;
}
static void run(){
  ssh_session s=ssh_new();ssh_channel channel=nullptr;
  bool connected=false;long timeout=8;unsigned int port=22;
  if(s&&ssh_options_set(s,SSH_OPTIONS_HOST,profile.host)==SSH_OK&&ssh_options_set(s,SSH_OPTIONS_USER,profile.user)==SSH_OK&&
      ssh_options_set(s,SSH_OPTIONS_PORT,&port)==SSH_OK&&ssh_options_set(s,SSH_OPTIONS_TIMEOUT,&timeout)==SSH_OK&&
      ssh_connect(s)==SSH_OK&&!stopWanted.load()){
    if(!verify(s,profile.fingerprint))publish("SSH verification failed.\n");
    else if(!stopWanted.load()&&ssh_userauth_password(s,nullptr,profile.password)==SSH_AUTH_SUCCESS){
      wipe(profile.password,sizeof(profile.password));
      channel=ssh_channel_new(s);
      if(channel&&ssh_channel_open_session(channel)==SSH_OK&&ssh_channel_request_pty_size(channel,"dumb",80,24)==SSH_OK&&
         ssh_channel_request_shell(channel)==SSH_OK)connected=true;
      else publish("SSH shell/PTY unavailable.\n");
    }else publish("SSH authentication failed or cancelled.\n");
  }else publish("SSH connection failed or cancelled.\n");
  wipe(profile.password,sizeof(profile.password));
  if(connected){
    ssh_set_blocking(s,0);state.store(State::Connected);publish("SSH connected. Commands are sent to the remote shell.\n");
    Line line{};size_t sent=0,length=0;uint32_t sendAt=0;
    while(!stopWanted.load()&&ssh_is_connected(s)&&ssh_channel_is_open(channel)&&!ssh_channel_is_eof(channel)){
      char chunk[257];bool failed=false;
      for(int stream=0;stream<2;++stream){
        int n=ssh_channel_read_nonblocking(channel,chunk,256,stream);
        if(n>0){chunk[n]=0;publish(chunk);}else if(n==SSH_ERROR){failed=true;break;}
      }
      if(failed)break;
      if(sent==length&&xQueueReceive(input,&line,0)==pdPASS){sent=0;length=strlen(line.text);sendAt=millis();}
      if(sent<length){
        int n=ssh_channel_write(channel,line.text+sent,length-sent);
        if(n>0)sent+=n;else if(n!=SSH_AGAIN&&n!=0)break;
        if((uint32_t)(millis()-sendAt)>5000)break;
      }
      vTaskDelay(pdMS_TO_TICKS(15)>0?pdMS_TO_TICKS(15):1);
    }
    wipe(&line,sizeof(line));publish("\nSSH disconnected.\n");
  }
  if(channel){ssh_channel_close(channel);ssh_channel_free(channel);}
  if(s){ssh_disconnect(s);ssh_free(s);}
  Line discard{};while(xQueueReceive(input,&discard,0)==pdPASS)wipe(&discard,sizeof(discard));
  State outcome=connected||stopWanted.load()?State::Closed:State::Failed;stopWanted.store(false);state.store(outcome);
}
static void task(void*){
  libssh_begin();
  for(;;){if(startWanted.exchange(false)){if(stopWanted.load()){wipe(profile.password,sizeof(profile.password));state.store(State::Closed);stopWanted.store(false);}else run();}
    vTaskDelay(pdMS_TO_TICKS(30)>0?pdMS_TO_TICKS(30):1);}
}
#endif
static void init(){
#if CROWTERM_SSH
  input=xQueueCreate(4,sizeof(Line));output=xQueueCreate(12,sizeof(Output));
  ready=input&&output&&xTaskCreate(task,"crow-ssh",32768,nullptr,1,nullptr)==pdPASS;
#endif
}
static bool connect(const char*h,const char*u,const char*p,const char*f){
  State s=state.load();
  if(!ready||s==State::Connecting||s==State::Connected||!fieldValid(h,sizeof(profile.host))||
     !fieldValid(u,sizeof(profile.user))||!p||strlen(p)>=sizeof(profile.password)||!fingerprintValid(f))return false;
  storage::copy(profile.host,sizeof(profile.host),h);storage::copy(profile.user,sizeof(profile.user),u);
  storage::copy(profile.password,sizeof(profile.password),p);storage::copy(profile.fingerprint,sizeof(profile.fingerprint),f);
  stopWanted.store(false);state.store(State::Connecting);startWanted.store(true);return true;
}
static void stop(){if(state.load()==State::Connected||state.load()==State::Connecting)stopWanted.store(true);}
static bool send(const char *text,bool newline=true){
  if(state.load()!=State::Connected||!text||strlen(text)>256)return false;
  Line l{};snprintf(l.text,sizeof(l.text),"%s%s",text,newline?"\n":"");bool ok=xQueueSend(input,&l,0)==pdPASS;wipe(&l,sizeof(l));return ok;
}
} // namespace crowSSH
