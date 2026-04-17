/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Bot.cpp                                            :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/14 13:53:44 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/16 11:21:00 by afajnoro         ###   ########.fr       */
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

static const std::string IRC_BOLD  = "\x02";
static const std::string IRC_RESET = "\x0F";
static const std::string IRC_COLOR = "\x03";

// fg: 0-15 common, bg: -1 means "no background"
static std::string ircColor(int fg, const std::string &s, int bg)
{
    std::ostringstream oss;
    oss << IRC_COLOR;
    if (fg < 10) oss << "0";
    oss << fg;

    if (bg >= 0)
    {
        oss << ",";
        if (bg < 10) oss << "0";
        oss << bg;
    }

    return oss.str() + s + IRC_RESET;
}

static std::vector<std::string> splitWords(const std::string &s)
{
    std::vector<std::string> out;
    std::istringstream iss(s);
    std::string w;
    while (iss >> w)
        out.push_back(w);
    return out;
}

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

    t.name="neon";  t.prefix="⚡ Trillian-Astra ⚡"; t.ok="✅"; t.warn="⚠️"; t.err="❌"; t.sparkle="⚡";
    t.nickFg = 10; t.nickBg = -1; // light green
    _themes[t.name]=t;

    t.name="cozy";  t.prefix="Trillian-Astra 👑"; t.ok="ok"; t.warn="note"; t.err="oops"; t.sparkle="*"; t.nickFg = 14; t.nickBg = -1; // light gray
    _themes[t.name]=t;

    t.name="42";    t.prefix="✦ 42 Trillian-Astra ✦"; t.ok="★"; t.warn="☆"; t.err="✖"; t.sparkle="✦"; t.nickFg = 12; t.nickBg = -1; // blue-ish
    _themes[t.name]=t;

    t.name="girly"; t.prefix="💗 Trillian-Astra 💜"; t.ok="✨"; t.warn="💫"; t.err="💔"; t.sparkle="💖"; t.nickFg = 13; t.nickBg = -1; // pink-ish
    _themes[t.name]=t;

    _themeGlobal = "neon";

    // defaults
    _colorsGlobal = true;
    _rulesDefault = "Rules: be kind • no spam • keep it cozy • respect the stars ✦";
    _startTime = std::time(NULL);
    _linesIn = _privmsgIn = _commandsIn = _repliesOut = _rateDrops = 0;

    _windowStart = 0;
    _sentInWindow = 0;
    _pendingPingAt = 0;

    //help strings
    _help["!help"]  = "!help [command] — show help";
    _help["!theme"] = "!theme <name> [#chan] — set theme (neon/cozy/42/girly)";
    _help["!colors"] = "!colors on|off [#chan] — toggle color codes";
    _help["!motivation"]= "!motivation — random quote";
    _help["!fortune"] = "!fortune — tarot pull";
    _help["!about"]   = "!about — bot info";
    _help["!uptime"]  = "!uptime — how long I've been running";
    _help["!time"]  = "!time — current time";
    _help["!stats"] = "!stats — counters";
    _help["!selftest"]  = "!selftest — internal status + ping RTT";
    _help["!names"] = "!names [#chan] — list users (from NAMES)";
    _help["!welcome"] = "!welcome on|off — greet joins (default: ON)";
    _help["!rules"] = "!rules — show rules";
    _help["!ping"] = "!ping — pong";
    _help["!roll"] = "!roll — 1..100";
    _help["!8ball"] = "!8ball <question> — wisdom";
    _help["!invite"] = "!invite <nick> [#chan] — (ops) invite user";
    _help["!kick"] = "!kick <nick> [#chan] [reason] — (ops) kick user";
    _help["!quiet"] = "!quiet on|off — (ops) silence bot in channel";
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
    _linesIn++;
    std::cout << "[srv] " << line << "\n";

    IrcCommand cmd = IrcParser::parse(line);
    if (cmd.cmd.empty())
        return;
    
    //track joins
    if (cmd.cmd == "JOIN" && cmd.params.size() >= 1)
    {
        std::string chan = cmd.params[0];
        std::string fromNick = senderNickFromRaw(line);

        if (!chan.empty() && chan[0] == '#')
        {
            if (fromNick == _nick)
                _joined.insert(chan);

            // welcome others if enabled and we are in the channel
            std::map<std::string,bool>::iterator wit = _welcomeByChannel.find(chan);
            bool welcomeOn = (wit != _welcomeByChannel.end() ? wit->second : true); //on by default

            std::map<std::string,bool>::iterator qit = _quietByChannel.find(chan);
            bool quiet = (qit != _quietByChannel.end() ? qit->second : false);

            if (welcomeOn && !quiet && fromNick != _nick && _joined.find(chan) != _joined.end())
            {
                time_t now = std::time(NULL);
                time_t &last = _lastWelcomeByChannel[chan];   // default 0 if not present

                // one welcome per channel every 2 seconds
                if (now - last >= 2)
                {
                    last = now;
                    sendLine("PRIVMSG " + chan + " :" + fmtChat(chan, "ok", fromNick, "welcome to " + chan + " ✦"));
                    _repliesOut++;
                }
            }
        }
        return;
    }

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

    if (cmd.cmd == "353")
    {
        //find channel in params
        std::string chan;
        for (size_t i = 0; i < cmd.params.size(); ++i)
            if (!cmd.params[i].empty() && cmd.params[i][0] == '#')
            chan = cmd.params[i];

        if (!chan.empty() && cmd.params.size() >= 1)
        {
            std::string names = cmd.params[cmd.params.size() - 1];
            if (!_namesBuf[chan].empty())
            _namesBuf[chan] += " ";
            _namesBuf[chan] += names;
        }
        return;
    }

    if (cmd.cmd == "366")
    {
        std::string chan;
        for (size_t i = 0; i < cmd.params.size(); ++i)
            if (!cmd.params[i].empty() && cmd.params[i][0] == '#')
            chan = cmd.params[i];

        if (chan.empty())
            return;

        //op + member cache from buffer
        std::string all = _namesBuf[chan]; _namesBuf.erase(chan);

        std::vector<std::string> toks = splitWords(all);
        std::set<std::string> ops;
        for (size_t i = 0; i < toks.size(); ++i)
        {
            if (!toks[i].empty() && toks[i][0] == '@')
            ops.insert(toks[i].substr(1));
        }
        _opsByChan[chan] = ops;

        // Reply if someone requested
        std::map<std::string,std::string>::iterator pit = _pendingNamesReplyTo.find(chan);
        if (pit != _pendingNamesReplyTo.end())
        {
            std::string dest = pit->second;
            _pendingNamesReplyTo.erase(pit);

            //trim long lists a bit to avoid huge lines
            std::string msg = all;
            if (msg.size() > 320)
                msg = msg.substr(0, 320) + "...";

            replyMsg(dest, "ok", "", "names in " + chan + ": " + msg);
        }
        return;
    }

    if (cmd.cmd == "PONG" && !_pendingPingToken.empty() && cmd.params.size() >= 1)
    {
        std::string tok = cmd.params[cmd.params.size() - 1];
        if (tok == _pendingPingToken && !_pendingPingReplyTo.empty())
        {
            time_t now = std::time(NULL);
            long dt = (long)(now - _pendingPingAt);
            std::ostringstream oss;
            oss << "selftest ping RTT ≈ " << dt << "s";
            replyMsg(_pendingPingReplyTo, "ok", "", oss.str());
            _pendingPingToken.clear();
            _pendingPingReplyTo.clear();
            _pendingPingAt = 0;
        }
        return;
    }

    // Chat commands
    if (cmd.cmd == "PRIVMSG")
    {
        _privmsgIn++;
        handlePrivmsg(line, cmd);
        return;
    }


}

bool Bot::isRequesterOp(const std::string &chan, const std::string &nick) const
{
    std::map<std::string, std::set<std::string> >::const_iterator it = _opsByChan.find(chan);
    if (it == _opsByChan.end())
        return false;
    return it->second.find(nick) != it->second.end();
}

static void themeFlavor(const std::string &theme, std::string &head, std::string &tail)
{
    if (theme == "neon") {
        head = "⚡";
        tail = "⚡ Move with energy.";
    } else if (theme == "cozy") {
        head = "🕯️";
        tail = "🕯️ Soft steps still count.";
    } else if (theme == "42") {
        head = "✦";
        tail = "✦ The answer is: keep going.";
    } else if (theme == "girly") {
        head = "💗";
        tail = "💗 You've got this.";
    } else {
        head = "🔮";
        tail = "";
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
    
    _commandsIn++;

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

    // Quiet mode: ignore channel commands unless op
    if (isChannel)
    {
        std::map<std::string,bool>::iterator qit = _quietByChannel.find(replyTarget);
        bool quiet = (qit != _quietByChannel.end() ? qit->second : false);
        if (quiet && !isRequesterOp(replyTarget, fromNick) && word != "!quiet" && word != "!welcome")
        return;
    }

    if (!canRunCmd(fromNick, word))
        return;

    // !help [command]
    if (word == "!help")
    {
        if (rest.empty())
        {
            replyMsg(replyTarget, "ok", fromNick,
                 "Commands: !help !theme !colors !motivation !fortune !about !uptime !time !stats !selftest "
                 "!names !welcome !rules !ping !roll !8ball !invite !kick !quiet");
            return;
        }
        std::string key = rest;
        if (!key.empty() && key[0] != '!')
            key = "!" + key;

        std::map<std::string,std::string>::iterator hit = _help.find(key);
        if (hit == _help.end())
            replyMsg(replyTarget, "err", fromNick, "no help for " + key + " (try !help)");
        else
            replyMsg(replyTarget, "ok", fromNick, hit->second);
        return;
    }

    if (word == "!about")
    {
        replyMsg(replyTarget, "ok", fromNick,
             "Trillian-Astra — themed IRC bot (neon/cozy/42/girly). Try !help.");
        return;
    }

    if (word == "!uptime")
    {
        replyMsg(replyTarget, "ok", fromNick, "uptime: " + uptimeString());
        return;
    }

    if (word == "!time")
    {
        replyMsg(replyTarget, "ok", fromNick, "time: " + timeString());
        return;
    }

    if (word == "!stats")
    {
        std::ostringstream oss;
        oss << "stats: lines=" << _linesIn
        << " privmsg=" << _privmsgIn
        << " cmds=" << _commandsIn
        << " replies=" << _repliesOut
        << " drops=" << _rateDrops
        << " chans=" << _joined.size();
        replyMsg(replyTarget, "ok", fromNick, oss.str());
        return;
    }

    if (word == "!selftest")
    {
        std::ostringstream oss;
        oss << "selftest: connected=" << (_fd >= 0 ? "yes" : "no")
        << " joined=" << (_autoJoined ? "yes" : "no")
        << " outbuf=" << _outbuf.size();

        replyMsg(replyTarget, "ok", fromNick, oss.str());

        // ping RTT follow-up
        _pendingPingToken = "tril_" + fromNick;
        _pendingPingAt = std::time(NULL);
        _pendingPingReplyTo = replyTarget;
        sendLine("PING :" + _pendingPingToken);
        return;
    }

    if (word == "!motivation")
    {
        static const char *q[] = {
            "Don't Panic.",
            "Better to be happy than right.",
            "Let the past hold on to itself and let the present move forward into the future.",
            "I may not have gone where I intended to go, but I think I have ended up where I needed to be.",
            "Time is an illusion. Lunchtime doubly so.",
            "I love deadlines. I love the whooshing noise they make as they go by.",
            "One is never alone with a rubber duck.",
            "The answer to the great question...of Life, the Universe and Everything...is...forty-two."
            
        };
        int n = (int)(sizeof(q)/sizeof(q[0]));
        replyMsg(replyTarget, "ok", fromNick, q[std::rand() % n]);
        return;
    }

    if (word == "!fortune")
    {
        struct Card { const char *name; const char *meaning; const char *advice; };

        static const Card majorArcana[] = {
            {"The Fool", "New beginnings.", "Take the first step, brave, and practical."},
            {"The Magician", "Skill meets opportunity.", "Use what you already have. Make a simple plan and start."},
            {"The High Priestess", "Inner knowing.", "Pause and listen, you already know the answer."},
            {"The Empress", "Growth and care.", "Nurture the thing you want to grow, feed it time and attention."},
            {"The Emperor", "Structure and authority.", "Set one rule, one boundary, one deadline, and then follow it."},
            {"The Hierophant", "Learning and tradition.", "Ask for guidance or follow a proven method."},
            {"The Lovers", "Alignment and choice.", "Choose what matches your values, then commit."},
            {"The Chariot", "Drive and control.", "Pick a direction and remove distractions for one focused sprint."},
            {"Strength", "Gentle power.", "Be kind, but firm. Consistency beats intensity."},
            {"The Hermit", "Reflection.", "Step back. Solve the next step, not the whole mountain."},
            {"Wheel of Fortune", "Change in motion.", "Stay flexible, prepare two options and adapt fast."},
            {"Justice", "Balance and truth.", "Be honest. Fix what's unfair or unclear, write it down."},
            {"The Hanged Man", "New perspective.", "Stop pushing. Try the opposite approach once."},
            {"Death", "Endings → renewal.", "Let something go today so the next chapter can start."},
            {"Temperance", "Harmony.", "Mix patience with progress: steady pace, no extremes."},
            {"The Devil", "Attachments.", "Name the trap. Break one small habit that feeds it."},
            {"The Tower", "Sudden clarity.", "Rebuild from facts. Keep what works, drop what doesn't."},
            {"The Star", "Hope and guidance.", "Do one hopeful action now, future YOU will thank you."},
            {"The Moon", "Uncertainty.", "Don't guess. Gather one more piece of info first."},
            {"The Sun", "Success and clarity.", "Share progress and keep going, you're on the right track."},
            {"Judgement", "A wake-up call.", "Make the decision you've been delaying. Do it cleanly."},
            {"The World", "Completion.", "Wrap it up. Finish even if it's not perfect."}
        };

    static const int majorArcanaCount = (int)(sizeof(majorArcana) / sizeof(majorArcana[0]));

    int pick = std::rand() % majorArcanaCount;

     std::string theme = themeForTarget(replyTarget);

    std::string head, tail;
    themeFlavor(theme, head, tail);

    std::string msg =
        head + " " + std::string(majorArcana[pick].name) +
        " — " + majorArcana[pick].meaning +
        " | Recommendation: " + majorArcana[pick].advice;

    if (!tail.empty())
        msg += " " + tail;

    replyMsg(replyTarget, "ok", fromNick, msg);
    return;
}

if (word == "!rules")
{
    replyMsg(replyTarget, "ok", fromNick, _rulesDefault);
    return;
}

// !welcome on|off (channel only)
if (word == "!welcome")
{
    if (!isChannel)
    {
        replyMsg(replyTarget, "warn", fromNick, "use !welcome on|off in a channel");
        return;
    }
    //show status if no args
    if (rest.empty())
    {
        bool on = false;
        std::map<std::string,bool>::iterator it = _welcomeByChannel.find(replyTarget);
        if (it != _welcomeByChannel.end()) on = it->second;

        replyMsg(replyTarget, "ok", fromNick, std::string("welcome messages: ") + (on ? "ON" : "OFF"));
        return;
    }
    if (rest == "on")
    {
        _welcomeByChannel[replyTarget] = true;
        replyMsg(replyTarget, "ok", fromNick, "welcome messages: ON");
    }
    else if (rest == "off")
    {
        _welcomeByChannel[replyTarget] = false;
        replyMsg(replyTarget, "ok", fromNick, "welcome messages: OFF");
    }
    else
        replyMsg(replyTarget, "warn", fromNick, "usage: !welcome on|off");
    return;
}

// !colors on|off [#chan]
if (word == "!colors")
{
    std::istringstream iss(rest);
    std::string onoff, chanArg;
    iss >> onoff >> chanArg;

    bool isOn = (onoff == "on");
    bool isOff = (onoff == "off");

    if (!isOn && !isOff)
    {
        replyMsg(replyTarget, "warn", fromNick, "usage: !colors on|off [#channel]");
        return;
    }

    if (!chanArg.empty() && chanArg[0] == '#')
        _colorsByChannel[chanArg] = isOn;
    else if (isChannel)
        _colorsByChannel[replyTarget] = isOn;
    else
        _colorsGlobal = isOn;

    replyMsg(replyTarget, "ok", fromNick, std::string("colors ") + (isOn ? "ON" : "OFF"));
    return;
}

// !names [#chan]
if (word == "!names")
{
    std::string chan = replyTarget;
    if (!rest.empty() && rest[0] == '#')
        chan = rest;

    if (chan.empty() || chan[0] != '#')
    {
        replyMsg(replyTarget, "warn", fromNick, "usage: !names #channel (or run it inside a channel)");
        return;
    }

    _pendingNamesReplyTo[chan] = replyTarget;
    sendLine("NAMES " + chan);
    replyMsg(replyTarget, "ok", fromNick, "requesting NAMES for " + chan + "...");
    return;
}

// Basics
if (word == "!ping")
{
    replyMsg(replyTarget, "ok", fromNick, "pong");
    return;
}

if (word == "!roll")
{
    int n = 1 + (std::rand() % 100);
    std::ostringstream oss;
    oss << "rolled " << n << "/100";
    replyMsg(replyTarget, "ok", fromNick, oss.str());
    return;
}

if (word == "!8ball")
{
    if (rest.empty())
    {
        replyMsg(replyTarget, "warn", fromNick, "usage: !8ball <question>");
        return;
    }
    static const char *answers[] = {
        "Signs point to yes.",
        "Absolutely.",
        "Yes — but be patient.",
        "Nope.",
        "Ask again later.",
        "Cannot predict now.",
        "Very doubtful.",
        "42 says: maybe."
    };
    int n = (int)(sizeof(answers)/sizeof(answers[0]));
    replyMsg(replyTarget, "ok", fromNick, std::string("🎱 ") + answers[std::rand()%n]);
    return;
}

// !quiet on|off (ops only, channel only)
if (word == "!quiet")
{
    if (!isChannel)
    {
        replyMsg(replyTarget, "warn", fromNick, "use !quiet on|off in a channel");
        return;
    }
    if (!isRequesterOp(replyTarget, fromNick))
    {
        replyMsg(replyTarget, "err", fromNick, "op-only command");
        return;
    }
    if (rest == "on")
    {
        _quietByChannel[replyTarget] = true;
        replyMsg(replyTarget, "ok", fromNick, "quiet mode: ON");
    }
    else if (rest == "off")
    {
        _quietByChannel[replyTarget] = false;
        replyMsg(replyTarget, "ok", fromNick, "quiet mode: OFF");
    }
    else
        replyMsg(replyTarget, "warn", fromNick, "usage: !quiet on|off");
    return;
}

// !invite <nick> [#chan] (ops only)
if (word == "!invite")
{
    std::istringstream iss(rest);
    std::string nick2, chan;
    iss >> nick2 >> chan;

    if (nick2.empty())
    {
        replyMsg(replyTarget, "warn", fromNick, "usage: !invite <nick> [#channel]");
        return;
    }

    if (chan.empty())
        chan = (isChannel ? replyTarget : "");

    if (chan.empty() || chan[0] != '#')
    {
        replyMsg(replyTarget, "warn", fromNick, "need a channel (run in channel or pass #chan)");
        return;
    }

    if (!isRequesterOp(chan, fromNick))
    {
        replyMsg(replyTarget, "err", fromNick, "op-only command (I need op list; run !names first if unknown)");
        return;
    }

    if (!isRequesterOp(chan, _nick))
    {
        replyMsg(replyTarget, "err", fromNick,
            "I'm not an operator in " + chan + ". Give me op: MODE " + chan + " +o " + _nick);
        return;
    }

    sendLine("INVITE " + nick2 + " " + chan);
    replyMsg(replyTarget, "ok", fromNick, "inviting " + nick2 + " to " + chan);
    return;
}

// !kick <nick> [#chan] [reason...] (ops only)
if (word == "!kick")
{
    std::istringstream iss(rest);
    std::string nick2, chan;
    iss >> nick2 >> chan;

    if (nick2.empty())
    {
        replyMsg(replyTarget, "warn", fromNick, "usage: !kick <nick> [#channel] [reason]");
        return;
    }

    std::string reason;
    std::getline(iss, reason);
    reason = ltrim(reason);
    if (reason.empty())
        reason = "kicked";

    if (chan.empty() || chan[0] != '#')
    {
        // If second token isn't a channel, treat it as part of reason
        if (!chan.empty())
            reason = ltrim(chan + " " + reason);
        chan = (isChannel ? replyTarget : "");
    }

    if (chan.empty() || chan[0] != '#')
    {
        replyMsg(replyTarget, "warn", fromNick, "need a channel (run in channel or pass #chan)");
        return;
    }

    if (!isRequesterOp(chan, fromNick))
    {
        replyMsg(replyTarget, "err", fromNick, "op-only command (I need op list; run !names first if unknown)");
        return;
    }

    if (!isRequesterOp(chan, _nick))
    {
        replyMsg(replyTarget, "err", fromNick,
            "I'm not an operator in " + chan + ". Give me op: MODE " + chan + " +o " + _nick);
        return;
    }
    
    sendLine("KICK " + chan + " " + nick2 + " :" + reason);
    replyMsg(replyTarget, "ok", fromNick, "kicking " + nick2 + " (" + reason + ")");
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
    replyMsg(replyTarget, "err", fromNick, "unknown command. try !help");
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

    return IRC_BOLD + t.prefix + IRC_RESET + " " + tag + " " + text;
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

bool Bot::colorsOnForTarget(const std::string &replyTarget) const
{
    if (!replyTarget.empty() && replyTarget[0] == '#')
    {
        std::map<std::string,bool>::const_iterator it = _colorsByChannel.find(replyTarget);
        if (it != _colorsByChannel.end())
            return it->second;
    }
    return _colorsGlobal;
}

std::string Bot::fmtChat(const std::string &replyTarget, const std::string &kind, const std::string &fromNick, const std::string &text) const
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

    std::string who = fromNick;
    if (!who.empty())
    {
        if (colorsOnForTarget(replyTarget))
            who = ircColor(t.nickFg, who, t.nickBg) + ":";
        else
            who = who + ":";
    }

    if (!who.empty())
        return IRC_BOLD + t.prefix + IRC_RESET + " " + tag + " " + who + " " + text;
    return IRC_BOLD + t.prefix + IRC_RESET + " " + tag + " " + text;
}

void Bot::replyMsg(const std::string &replyTarget, const std::string &kind, const std::string &fromNick, const std::string &text)
{
    if (!canSendNow())
    {
        _rateDrops++;
        return;
    }
    sendLine("PRIVMSG " + replyTarget + " :" + fmtChat(replyTarget, kind, fromNick, text));
    _repliesOut++;
}

bool Bot::canSendNow()
{
    time_t now = std::time(NULL);
    if (_windowStart == 0) _windowStart = now;

    if (now - _windowStart >= 3)
    {
        _windowStart = now;
        _sentInWindow = 0;
    }

    if (_sentInWindow >= 5) // 5 msgs per 3 seconds
        return false;

    _sentInWindow++;
    return true;
}

bool Bot::canRunCmd(const std::string &fromNick, const std::string &cmd)
{
    time_t now = std::time(NULL);
    std::string key = fromNick + "|" + cmd;

    std::map<std::string, time_t>::iterator it = _lastCmdByNick.find(key);
    if (it != _lastCmdByNick.end() && (now - it->second) < 1)
        return false;

    _lastCmdByNick[key] = now;
    return true;
}

std::string Bot::uptimeString() const
{
    time_t now = std::time(NULL);
    long s = (long)(now - _startTime);
    long h = s / 3600; s %= 3600;
    long m = s / 60;   s %= 60;

    std::ostringstream oss;
    oss << h << "h " << m << "m " << s << "s";
    return oss.str();
}

std::string Bot::timeString() const
{
    time_t now = std::time(NULL);
    struct tm *lt = std::localtime(&now);
    char buf[64];
    if (lt && std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", lt))
        return std::string(buf);
    return "unknown time";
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