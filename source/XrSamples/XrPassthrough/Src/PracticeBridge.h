#pragma once
#include <jni.h>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <vector>
#include <string>
namespace transfer {
struct Request {
    int op;
    std::vector<jint> data;
    std::string result;
    std::condition_variable done;
};
inline std::mutex lock;
inline std::shared_ptr<Request> pending;
inline std::shared_ptr<Request> take(){
    std::lock_guard<std::mutex> g(lock);
    auto r=pending;pending.reset();return r;
}
inline void finish(const std::shared_ptr<Request>& r,const std::string& result){
    std::lock_guard<std::mutex> g(lock);
    r->result=result;r->done.notify_one();
}
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_oculus_PracticeServer_request(JNIEnv* env,jclass,jint op,jintArray notes){
    auto r=std::make_shared<transfer::Request>();
    r->op=op;r->data.resize(env->GetArrayLength(notes));
    if(!r->data.empty())env->GetIntArrayRegion(notes,0,r->data.size(),r->data.data());
    std::unique_lock<std::mutex> g(transfer::lock);
    if(transfer::pending)return env->NewStringUTF("BUSY");
    transfer::pending=r;
    if(!r->done.wait_for(g,std::chrono::seconds(3),[&]{return !r->result.empty();})){
        if(transfer::pending==r)transfer::pending.reset();
        return env->NewStringUTF("NOT_ACTIVE");
    }
    return env->NewStringUTF(r->result.c_str());
}
