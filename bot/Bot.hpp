/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Bot.hpp                                            :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/14 13:49:17 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/14 18:34:27 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

// bot/Bot.hpp
#ifndef BOT_HPP
#define BOT_HPP

#include <string>
#include <map>
#include "IrcParser.hpp"

class Bot
{
public:
    Bot(const std::string &host, int port,
        const std::string &password, const std::string &nick);

    ~Bot();

    bool connectAndRegister();
    void run();

private:
    struct Theme {
        std::string name;
        std::string prefix;  // e.g. "⚡ Trillian-Astra ⚡"
        std::string ok;
        std::string warn;
        std::string err;
        std::string sparkle;
    };

    std::map<std::string, Theme> _themes;
    std::string _themeGlobal;
    std::map<std::string, std::string> _themeByChannel;

    std::string themeForTarget(const std::string &replyTarget) const;
    std::string fmt(const std::string &replyTarget, const std::string &kind, const std::string &text) const;
    bool setThemeForTarget(const std::string &replyTarget, const std::string &name);

    Bot(const Bot &);
    Bot &operator=(const Bot &);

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