// Private Redis and PostgreSQL servers for the tests of the content server back ends.
//
// Each server runs in its own temporary directory on a free local port, under `timeout`, and is
// stopped through the process id of its own start. If the server programs are not installed
// (CI containers), the tests using them are skipped with a warning.

#pragma once

#include "TestCommon.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace GridTest
{
inline bool isExecutable(const std::string &path)
{
  return !path.empty() && access(path.c_str(), X_OK) == 0;
}

inline std::string firstExecutable(const std::vector<std::string> &candidates)
{
  for (const auto &c : candidates)
    if (isExecutable(c))
      return c;
  return "";
}

inline std::string postgresBinDir()
{
  for (const char *dir : {"/usr/pgsql-17/bin", "/usr/pgsql-16/bin", "/usr/pgsql-15/bin",
                          "/usr/pgsql-14/bin", "/usr/pgsql-13/bin", "/usr/lib/postgresql/16/bin",
                          "/usr/lib/postgresql/15/bin", "/usr/bin"})
  {
    std::string d = dir;
    if (isExecutable(d + "/initdb") && isExecutable(d + "/postgres"))
      return d;
  }
  return "";
}

inline std::string redisServerProgram()
{
  return firstExecutable({"/usr/bin/redis-server", "/usr/local/bin/redis-server"});
}

inline int freePort()
{
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0)
    return -1;
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  socklen_t len = sizeof(addr);
  int port = -1;
  if (bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0 &&
      getsockname(fd, reinterpret_cast<sockaddr *>(&addr), &len) == 0)
    port = ntohs(addr.sin_port);
  close(fd);
  return port;
}

inline bool portAccepts(int port)
{
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0)
    return false;
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons(port);
  bool ok = (connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0);
  close(fd);
  return ok;
}

inline std::string fileContents(const std::string &name)
{
  std::ifstream in(name);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Start a program under `timeout` with stdout and stderr in a log file. Returns the pid.
inline pid_t startProgram(const std::vector<std::string> &args, const std::string &logFile,
                          int maxSeconds = 600)
{
  std::vector<std::string> all = {"timeout", std::to_string(maxSeconds)};
  all.insert(all.end(), args.begin(), args.end());
  pid_t pid = fork();
  if (pid == 0)
  {
    FILE *log = freopen(logFile.c_str(), "w", stdout);
    (void)log;
    dup2(fileno(stdout), fileno(stderr));
    std::vector<char *> argv;
    for (auto &a : all)
      argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    execvp("timeout", argv.data());
    _exit(127);
  }
  return pid;
}

inline void stopProgram(pid_t &pid, int sig = SIGTERM)
{
  if (pid <= 0)
    return;
  kill(pid, sig);
  for (int i = 0; i < 200; i++)
  {
    if (waitpid(pid, nullptr, WNOHANG) == pid)
    {
      pid = -1;
      return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  kill(pid, SIGKILL);
  waitpid(pid, nullptr, 0);
  pid = -1;
}

inline bool programRunning(pid_t pid)
{
  return pid > 0 && waitpid(pid, nullptr, WNOHANG) == 0;
}

class RedisServer
{
 public:
  RedisServer() : itsDir("gridredis")
  {
    const std::string program = redisServerProgram();
    if (program.empty())
    {
      itsError = "redis-server is not installed";
      return;
    }
    itsPort = freePort();
    itsPid = startProgram({program, "--port", std::to_string(itsPort), "--bind", "127.0.0.1",
                           "--dir", itsDir.name(), "--save", "", "--appendonly", "no",
                           "--daemonize", "no"},
                          itsDir.name() + "/redis.log");
    for (int i = 0; i < 200 && programRunning(itsPid); i++)
    {
      if (portAccepts(itsPort))
        return;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    itsError = "redis-server did not start: " + fileContents(itsDir.name() + "/redis.log");
    stopProgram(itsPid);
  }
  ~RedisServer() { stop(); }
  RedisServer(const RedisServer &) = delete;
  RedisServer &operator=(const RedisServer &) = delete;

  bool running() const { return itsPid > 0; }
  const std::string &error() const { return itsError; }
  int port() const { return itsPort; }
  void stop() { stopProgram(itsPid); }

  // Send one inline command (no quoting) and return the first line of the reply
  std::string command(const std::string &cmd) const
  {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
      return "";
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(itsPort);
    std::string reply;
    if (connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0)
    {
      const std::string line = cmd + "\r\n";
      if (write(fd, line.data(), line.size()) == static_cast<ssize_t>(line.size()))
      {
        char ch = 0;
        while (read(fd, &ch, 1) == 1 && ch != '\n')
          if (ch != '\r')
            reply += ch;
      }
    }
    close(fd);
    return reply;
  }

 private:
  TempDir itsDir;
  int itsPort = -1;
  pid_t itsPid = -1;
  std::string itsError;
};

class PostgresServer
{
 public:
  PostgresServer() : itsDir("gridpg")
  {
    const std::string bin = postgresBinDir();
    if (bin.empty())
    {
      itsError = "PostgreSQL (initdb, postgres) is not installed";
      return;
    }
    const std::string data = itsDir.name() + "/data";
    pid_t init = startProgram({bin + "/initdb", "-D", data, "-A", "trust", "-U", "postgres",
                               "-E", "UTF8", "--no-sync", "--locale=C"},
                              itsDir.name() + "/initdb.log", 120);
    int status = 0;
    waitpid(init, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
    {
      itsError = "initdb failed: " + fileContents(itsDir.name() + "/initdb.log");
      return;
    }
    itsPort = freePort();
    itsPid = startProgram({bin + "/postgres", "-D", data, "-p", std::to_string(itsPort), "-k",
                           itsDir.name(), "-c", "listen_addresses=", "-c", "fsync=off", "-c",
                           "logging_collector=off"},
                          itsDir.name() + "/postgres.log");
    for (int i = 0; i < 400 && programRunning(itsPid); i++)
    {
      if (fileContents(itsDir.name() + "/postgres.log")
              .find("ready to accept connections") != std::string::npos)
        return;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    itsError = "postgres did not start: " + fileContents(itsDir.name() + "/postgres.log");
    stopProgram(itsPid, SIGINT);
  }
  ~PostgresServer() { stopProgram(itsPid, SIGINT); }
  PostgresServer(const PostgresServer &) = delete;
  PostgresServer &operator=(const PostgresServer &) = delete;

  bool running() const { return itsPid > 0; }
  const std::string &error() const { return itsError; }

  // Run an SQL file with psql, stopping at the first error. Returns the output on failure.
  std::string runSqlFile(const std::string &file) const
  {
    const std::string log = itsDir.name() + "/psql.log";
    pid_t pid = startProgram({postgresBinDir() + "/psql", "-X", "-q", "-v", "ON_ERROR_STOP=1",
                              "-h", itsDir.name(), "-p", std::to_string(itsPort), "-U",
                              "postgres", "-d", "postgres", "-f", file},
                             log, 60);
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
      return "";
    return "psql failed: " + fileContents(log);
  }

  std::string connectionString() const
  {
    return "host=" + itsDir.name() + " port=" + std::to_string(itsPort) +
           " user=postgres dbname=postgres";
  }

 private:
  TempDir itsDir;
  int itsPort = -1;
  pid_t itsPid = -1;
  std::string itsError;
};

}  // namespace GridTest
