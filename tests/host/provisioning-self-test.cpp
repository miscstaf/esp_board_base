#include "secrets/protocol.h"
#include <cassert>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
struct Store {
    std::map<std::string,std::string> values;
    bool wifi(const char *,const char *) { return true; }
    bool has(const char *a,const char *k) { return values.count(std::string(a)+":"+k); }
    bool remove(const char *a,const char *k) { values.erase(std::string(a)+":"+k); return true; }
    bool set(const char *a,const char *k,const void *v,size_t n) {
        values[std::string(a)+":"+k] = std::string(static_cast<const char *>(v),n); return true;
    }
};
int main(int argc,char **argv) {
    assert(argc==3);
    Store store;
    const std::string fixture="dummy-test-token";
    {std::ofstream f(argv[2],std::ios::binary); f << fixture;}
    auto run = [&](std::vector<std::string> args, bool wrong=false, bool locked=false) {
        int master, slave, output[2]; char name[128];
        assert(openpty(&master,&slave,name,nullptr,nullptr)==0);
        assert(pipe2(output,O_CLOEXEC)==0);
        fcntl(master,F_SETFD,FD_CLOEXEC); fcntl(slave,F_SETFD,FD_CLOEXEC);
        if(locked) assert(flock(slave,LOCK_EX|LOCK_NB)==0);
        args.insert(args.begin(),name); args.insert(args.begin(),argv[1]);
        std::vector<char *> raw; for(auto &s:args) raw.push_back(s.data()); raw.push_back(nullptr);
        const pid_t child=fork(); assert(child>=0);
        if(child==0) {
            dup2(output[1],STDOUT_FILENO); dup2(output[1],STDERR_FILENO);
            execv(raw[0],raw.data()); _exit(127);
        }
        close(output[1]);
        std::string line, printed;
        int status=0; bool finished=false; unsigned mutations=0;
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(4);
        while(std::chrono::steady_clock::now()<deadline) {
            pollfd p{master,POLLIN,0}; poll(&p,1,20);
            if(p.revents&POLLIN) {
                char c; if(read(master,&c,1)==1) {
                    if(c=='\n') {
                        if(line.rfind("SP1 ",0)==0) {
                            char buffer[device_secrets::kMaxLine+1]={};
                            assert(line.size()<=device_secrets::kMaxLine);
                            std::strcpy(buffer,line.c_str());
                            const char *response;
                            if(wrong) response="SP1 ERROR";
                            else response=device_secrets::execute(buffer,store);
                            if(line.rfind("SP1 SET ",0)==0 || line.rfind("SP1 DEL ",0)==0) ++mutations;
                            std::string reply=std::string(response)+"\r\n";
                            assert(write(master,reply.data(),reply.size())==static_cast<ssize_t>(reply.size()));
                        }
                        line.clear();
                    } else if(c!='\r') line+=c;
                }
            }
            if(waitpid(child,&status,WNOHANG)==child) {finished=true; break;}
        }
        if(!finished) {kill(child,SIGKILL); waitpid(child,&status,0);}
        char buf[1024]; ssize_t n;
        while((n=read(output[0],buf,sizeof(buf)))>0) printed.append(buf,n);
        close(output[0]); close(master); close(slave);
        assert(finished && WIFEXITED(status));
        assert(printed.find(fixture)==std::string::npos);
        if(wrong || locked) assert(mutations==0);
        return WEXITSTATUS(status);
    };
    assert(run({"set","first","token","--file",argv[2]})==0);
    assert(store.values.at("first:token")==fixture);
    assert(run({"has","first","token"})==0);
    assert(run({"has","second","token"})==3);
    assert(run({"set","second","token","--file",argv[2]})==0);
    assert(run({"delete","first","token"})==0);
    assert(run({"has","second","token"})==0);
    assert(run({"set","third","token","--file",argv[2]},true)==1);
    assert(run({"set","third","token","--file",argv[2]},false,true)==1);
    assert(store.values.count("third:token")==0);
    std::cout << "USB provisioning fixtures: upload/status/delete, namespace isolation, wrong firmware, port lock and no secret output: PASS\n";
}
