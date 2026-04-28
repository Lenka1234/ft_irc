/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Bot.hpp                                            :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/14 13:49:17 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/28 09:29:28 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

// bot/Bot.hpp
#ifndef BOT_HPP
#define BOT_HPP

#include <string>
#include <map>
#include "IrcParser.hpp"
#include <set>
#include <ctime>
#include <csignal>


class Bot
{
public:
    Bot(const std::string &host, int port,
        const std::string &password, const std::string &nick);

    ~Bot();

    void requestStop();
    void gracefulShutdown(const std::string &reason);

    bool connectAndRegister();
    void run();


private:
    static volatile sig_atomic_t _stopFlag;    
    struct Theme {
        std::string name;
        std::string prefix;  // e.g. "⚡ Trillian-Astra ⚡"
        std::string ok;
        std::string warn;
        std::string err;
        std::string sparkle;
       
        int nickFg; //color used for usernames inside bot messages
        int nickBg; // -1 for none
    };

    std::map<std::string, time_t> _lastWelcomeByChannel;
  
    //command help
    std::map<std::string, std::string> _help;

    //changing channels
    bool _colorsGlobal;
    std::map<std::string, bool> _colorsByChannel;
    std::map<std::string, bool> _welcomeByChannel;
    std::map<std::string, bool> _quietByChannel;

    //rules
    std::string _rulesDefault;

    //stats
    time_t _startTime;
    unsigned long _linesIn;
    unsigned long _privmsgIn;
    unsigned long _commandsIn;
    unsigned long _repliesOut;
    unsigned long _rateDrops;

    // joined channels (bot membership)
    std::set<std::string> _joined;

    // NAMES + pending replies
    std::map<std::string, std::string> _namesBuf; //chan -> "nick nick"
    std::map<std::string, std::set<std::string> > _opsByChan; // chan ->ops
    std::map<std::string, std::string> _pendingNamesReplyTo; //chan ->where to reply

    // selftest
    std::string _pendingPingToken;
    time_t _pendingPingAt;
    std::string _pendingPingReplyTo;

    // rate limiting
    time_t _windowStart;
    int _sentInWindow;
    std::map<std::string, time_t> _lastCmdByNick; //"nick|!cmd" -> last time

    std::map<std::string, Theme> _themes;
    std::string _themeGlobal;
    std::map<std::string, std::string> _themeByChannel;

    std::string themeForTarget(const std::string &replyTarget) const;
    std::string fmt(const std::string &replyTarget, const std::string &kind, const std::string &text) const;
    std::string fmtChat(const std::string  &replyTarget, const std::string &kind, const std::string &fromNick, const std::string &text) const;
    bool setThemeForTarget(const std::string &replyTarget, const std::string &name);
    bool colorsOnForTarget(const std::string &replyTarget) const;

    // command helpers
    bool canSendNow();
    bool canRunCmd(const std::string &fromNick, const std::string &cmd);
    void replyMsg(const std::string &replyTarget, const std::string &kind, const std::string &fromNick, const std::string &text);

    // parsing helpers
    bool isRequesterOp(const std::string &chan, const std::string &nick) const;
    std::string uptimeString() const;
    std::string timeString() const;

    Bot(const Bot &);
    //Bot &operator=(const Bot &);

    std::map<std::string, std::set<std::string> > _membersByChan;

    // join-triggered auto-op: remember who just joined and might need op
    std::map<std::string, std::string> _pendingAutoOpNickByChan;

    // helpers
    bool botIsOnlyOpIn(const std::string &chan) const;
    void scheduleAutoOpOnJoin(const std::string &chan, const std::string &joinerNick);
    void tryAutoOpAfterNames(const std::string &chan);

    void handoffOperatorsIfNeeded(const std::string &reason);

    bool connectSocket();
    //bool sendAll(const std::string &s);
    void handleLine(const std::string &line);
    void sendLine(const std::string &line);
    void flushOutbuf();
    void handlePrivmsg(const std::string &rawLine, const IrcCommand &cmd);

    std::string _host;
    int         _port;
    std::string _password;
    std::string _nick;
    

    int         _fd;
    std::string _inbuf;
    std::string _outbuf;
    
    std::string _autoJoin;
    bool _autoJoined;

};

#endif