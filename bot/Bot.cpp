/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Bot.cpp                                            :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/14 13:53:44 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/14 19:20:24 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

// bot/Bot.cpp
#include "Bot.hpp"

#include <cerrno>
#include <cstring>
#include <iostream>
#include <sstream>
#include <cstdlib>
#include <ctime>

#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <poll.h>

#include "../include/Framing.hpp"
#include "../include/IrcParser.hpp"

static std::string ltrim(const std::string &s)
{
    const std::string ws = " \t\r\n";
    std::string::size_type b = s.find_first_not_of(ws);
    if (b == std::string::npos)
        return "";
    return s.substr(b);
}

//extract nick from raw prefix: ":nick!user@host CMD ..." or ":nick CMD ..."
static std::string senderNickFromRaw(const std::string &raw)
{
    if (raw.empty() || raw[0] != ':')
        return "";

    std::string::size_type sp = raw.find(' ');
    if (sp == std::string::npos || sp <= 1)
        return "";

    std::string prefix = raw.substr(1, sp - 1); // nick!user@host OR servername
    std::string::size_type bang = prefix.find('!');
    if (bang != std::string::npos)
        return prefix.substr(0, bang);

    return prefix; // fallback (could be servername)
}

Bot::Bot(const std::string &host, int port,
         const std::string &password, const std::string &nick)
: _host(host), _port(port), _password(password), _nick(nick), _fd(-1), _inbuf(""), _autoJoin("#t"), _autoJoined(false)
{
    std::srand((unsigned int)(std::time(NULL) ^ getpid()));

    Theme t;

    t.name="neon"; t.prefix="⚡ Trillian-Astra ⚡"; t.ok="✅"; t.warn="⚠️"; t.err="❌"; t.sparkle="⚡";
    _themes[t.name]=t;

    t.name="cozy"; t.prefix="Trillian-Astra •"; t.ok="ok"; t.warn="note"; t.err="oops"; t.sparkle="*";
    _themes[t.name]=t;

    t.name="42"; t.prefix="✦ 42 Trillian-Astra ✦"; t.ok="★"; t.warn="☆"; t.err="✖"; t.sparkle="✦";
    _themes[t.name]=t;

    t.name="girly"; t.prefix="💗 Trillian-Astra 💜"; t.ok="✨"; t.warn="💫"; t.err="💔"; t.sparkle="💖";
    _themes[t.name]=t;

    _themeGlobal = "neon";
}

Bot::~Bot()
{
    if (_fd >= 0)
        close(_fd);
}

bool Bot::connectSocket()
{
    // Resolve host with getaddrinfo (IPv4)
    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    std::ostringstream ps;
    ps << _port;

    struct addrinfo *res = 0;
    int rc = getaddrinfo(_host.c_str(), ps.str().c_str(), &hints, &res);
    if (rc != 0 || !res)
    {
        std::cerr << "getaddrinfo failed: " << gai_strerror(rc) << "\n";
        return false;
    }

    _fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (_fd < 0)
    {
        std::cerr << "socket failed: " << std::strerror(errno) << "\n";
        freeaddrinfo(res);
        return false;
    }

    if (connect(_fd, res->ai_addr, res->ai_addrlen) < 0)
    {
        std::cerr << "connect failed: " << std::strerror(errno) << "\n";
        freeaddrinfo(res);
        close(_fd);
        _fd = -1;
        return false;
    }

    freeaddrinfo(res);

    // Non-blocking is nicer for poll loops
    if (fcntl(_fd, F_SETFL, O_NONBLOCK) < 0)
    {
        std::cerr << "fcntl(O_NONBLOCK) failed: " << std::strerror(errno) << "\n";
        close(_fd);
        _fd = -1;
        return false;
    }

    return true;
}

// bool Bot::sendAll(const std::string &s)
// {
//     // Phase 1: best-effort send loop (small messages only: PASS/NICK/USER/PONG)
//     // Phase 2 will replace this with outbuf + POLLOUT.
//     const char *p = s.c_str();
//     std::size_t left = s.size();

//     while (left > 0)
//     {
//         ssize_t n = send(_fd, p, left, 0);
//         if (n < 0)
//         {
//             if (errno == EAGAIN || errno == EWOULDBLOCK)
//                 continue; // tiny busy-wait OK for now (messages are tiny)
//             std::cerr << "send failed: " << std::strerror(errno) << "\n";
//             return false;
//         }
//         if (n == 0)
//             return false;

//         p += n;
//         left -= (std::size_t)n;
//     }
//     return true;
// }

void Bot::sendLine(const std::string &line)
{
    // Ensure IRC line ending
    if (line.size() >= 2 && line[line.size() - 2] == '\r' && line[line.size() - 1] == '\n')
        _outbuf += line;
    else
        _outbuf += line + "\r\n";
}

void Bot::flushOutbuf()
{
    if (_outbuf.empty())
        return;

    ssize_t n = send(_fd, _outbuf.c_str(), _outbuf.size(), 0);
    if (n < 0)
    {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return;
        std::cerr << "send failed: " << std::strerror(errno) << "\n";
        // hard exit on real send error
        close(_fd);
        _fd = -1;
        return;
    }
    if (n == 0)
        return;

    _outbuf.erase(0, (std::size_t)n);
}

bool Bot::connectAndRegister()
{
    if (!connectSocket())
        return false;

    // PASS / NICK / USER
    // IRC lines must end with \r\n.
    std::string user = "trillian"; // simple username

    // if (!sendAll("PASS " + _password + "\r\n"))
    //     return false;
    // if (!sendAll("NICK " + _nick + "\r\n"))
    //     return false;
    // if (!sendAll("USER " + user + " 0 * :" + _nick + "\r\n"))
    //     return false;

    sendLine("PASS " + _password);
    sendLine("NICK " + _nick);
    sendLine("USER trillian 0 * :" + _nick);

    // Try to flush immediately once (optional)
    flushOutbuf();

    std::cout << "[bot] connected + sent PASS/NICK/USER as " << _nick << "\n";
    return true;
}

void Bot::handleLine(const std::string &line)
{
    std::cout << "[srv] " << line << "\n";

    IrcCommand cmd = IrcParser::parse(line);
    if (cmd.cmd.empty())
        return;

    // After welcome, auto-join once 
    if (cmd.cmd == "001" && !_autoJoined)
    {
        if (!_autoJoin.empty())
            sendLine("JOIN " + _autoJoin);
        _autoJoined = true;
        return;
    }

    // INVITE <targetNick> <#chan> -> auto-join if invited
    if (cmd.cmd == "INVITE" && cmd.params.size() >= 2)
    {
        if (cmd.params[0] == _nick && !cmd.params[1].empty() && cmd.params[1][0] == '#')
            sendLine("JOIN " + cmd.params[1]);
        return;
    }

    // PING -> PONG
    if (cmd.cmd == "PING")
    {
        std::string token;
        if (!cmd.params.empty())
            token = cmd.params[0];

        if (!token.empty())
            sendLine("PONG :" + token);
        else
            sendLine("PONG");

        std::cout << "[bot] -> PONG\n";
        return;
    }

    // Chat commands
    if (cmd.cmd == "PRIVMSG")
    {
        handlePrivmsg(line, cmd);
        return;
    }
}

void Bot::handlePrivmsg(const std::string &rawLine, const IrcCommand &cmd)
{
    // cmd.params: [0]=target, [1]=text (trailing)
    if (cmd.params.size() < 2)
        return;

    const std::string target = cmd.params[0];
    std::string msg = ltrim(cmd.params[1]);
    if (msg.empty() || msg[0] != '!')
        return;

    //  for DMs and loop prevention.
    const std::string fromNick = senderNickFromRaw(rawLine);
    if (!fromNick.empty() && fromNick == _nick)
        return; // never respond to our own messages

    // Decide where to reply:
    // - channel message -> reply to channel
    // - DM to bot -> reply to sender
    bool isChannel = (!target.empty() && target[0] == '#');
    bool isDMToMe  = (target == _nick);

    if (!isChannel && !isDMToMe)
        return;

    std::string replyTarget = isChannel ? target : fromNick;
    if (replyTarget.empty())
        return;

    // Parse command word + rest
    std::string word;
    std::string rest;

    std::string::size_type sp = msg.find(' ');
    if (sp == std::string::npos)
    {
        word = msg;
        rest = "";
    }
    else
    {
        word = msg.substr(0, sp);
        rest = ltrim(msg.substr(sp + 1));
    }

    // ---- Commands ----
    if (word == "!help")
    {
        sendLine("PRIVMSG " + replyTarget + " :" +
         fmt(replyTarget, "ok",
             "Commands: !help | !ping | !roll | !8ball <question> | !theme <name>"));
        return;
    }

    if (word == "!ping")
    {
        sendLine("PRIVMSG " + replyTarget + " :" +
         fmt(replyTarget, "ok", "pong"));
        return;
    }

    if (word == "!roll")
    {
        int n = 1 + (std::rand() % 100);
        std::ostringstream oss;
        oss << "rolled " << n << "/100";

        sendLine("PRIVMSG " + replyTarget + " :" +
                fmt(replyTarget, "ok", oss.str()));
        return;
    }

    if (word == "!8ball")
    {
        if (rest.empty())
        {
            sendLine("PRIVMSG " + replyTarget + " :" + fmt(replyTarget, "warn", "usage: !8ball <question>"));
            return;
        }

        static const char *answers[] = {
            "Signs point to yes.",
            "Absolutely.",
            "Yes — but be patient.",
            "Nope.",
            "My sources say no.",
            "Ask again later.",
            "Cannot predict now.",
            "It is decidedly so.",
            "Very doubtful.",
            "Outlook good.",
            "Outlook not so good.",
            "42 says: I am the answer."
        };
        const int count = (int)(sizeof(answers) / sizeof(answers[0]));
        int pick = std::rand() % count;

        sendLine("PRIVMSG " + replyTarget + " :" +
         fmt(replyTarget, "ok", std::string("🎱 ") + answers[pick])); 
        return;
    }

    if (word == "!theme")
{
    if (rest.empty())
    {
        std::string cur = themeForTarget(replyTarget);
        sendLine("PRIVMSG " + replyTarget + " :" +
                 fmt(replyTarget, "ok", "themes: neon, cozy, 42, girly | current: " + cur +
                     " | usage: !theme <name>"));
        return;
    }

    if (!setThemeForTarget(replyTarget, rest))
    {
        sendLine("PRIVMSG " + replyTarget + " :" +
                 fmt(replyTarget, "err", "unknown theme '" + rest + "'. try: neon, cozy, 42, girly"));
        return;
    }

    sendLine("PRIVMSG " + replyTarget + " :" +
             fmt(replyTarget, "ok", "theme set to " + rest));
    return;
}
    sendLine("PRIVMSG " + replyTarget + " :" +
         fmt(replyTarget, "err", "unknown command. try !help"));
}

std::string Bot::themeForTarget(const std::string &replyTarget) const
{
    // Per-channel theme if set
    if (!replyTarget.empty() && replyTarget[0] == '#')
    {
        std::map<std::string,std::string>::const_iterator it = _themeByChannel.find(replyTarget);
        if (it != _themeByChannel.end())
            return it->second;
    }
    return _themeGlobal;
}

std::string Bot::fmt(const std::string &replyTarget, const std::string &kind, const std::string &text) const
{
    std::string tname = themeForTarget(replyTarget);
    std::map<std::string,Theme>::const_iterator it = _themes.find(tname);
    if (it == _themes.end())
        it = _themes.find("neon");

    const Theme &t = it->second;

    std::string tag = t.sparkle;
    if (kind == "ok") tag = t.ok;
    else if (kind == "warn") tag = t.warn;
    else if (kind == "err") tag = t.err;

    return t.prefix + " " + tag + " " + text;
}

bool Bot::setThemeForTarget(const std::string &replyTarget, const std::string &name)
{
    if (_themes.find(name) == _themes.end())
        return false;

    if (!replyTarget.empty() && replyTarget[0] == '#')
        _themeByChannel[replyTarget] = name;
    else
        _themeGlobal = name;

    return true;
}


void Bot::run()
{
    while (true)
    {
        struct pollfd pfd;
        pfd.fd = _fd;
        pfd.events = POLLIN;
        if (!_outbuf.empty())
            pfd.events |= POLLOUT;
        pfd.revents = 0;

        int r = poll(&pfd, 1, -1);
        if (r < 0)
        {
            if (errno == EINTR)
                continue;
            std::cerr << "poll failed: " << std::strerror(errno) << "\n";
            break;
        }

        if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL))
        {
            std::cerr << "[bot] disconnected\n";
            break;
        }

        if (pfd.revents & POLLOUT)
        {
            flushOutbuf();
            if (_fd < 0)
                break;
        }

        if (pfd.revents & POLLIN)
        {
            char buf[1024];
            ssize_t n = recv(_fd, buf, sizeof(buf), 0);
            if (n == 0)
            {
                std::cerr << "[bot] server closed connection\n";
                break;
            }
            if (n < 0)
            {
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                    continue;
                std::cerr << "recv failed: " << std::strerror(errno) << "\n";
                break;
            }

            _inbuf.append(buf, (std::size_t)n);

            // Use your existing framing
            std::vector<std::string> lines = Framing::extractLines(_inbuf);
            for (std::size_t i = 0; i < lines.size(); ++i)
                handleLine(lines[i]);
        }
    }
}