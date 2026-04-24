/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Client.hpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:44:38 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/20 12:13:11 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */


#ifndef CLIENT_HPP
# define CLIENT_HPP

# include <string>

struct Client
{
    int fd;

    bool pass_ok;
    bool registered;

    bool capActive;
    bool capEchoMessage;

    std::string nick;
    std::string user;
    std::string realname;

    std::string inbuf;
    std::string outbuf;

    Client()
        : fd(-1),
          pass_ok(false),
          registered(false),
          capActive(false),
          capEchoMessage(false)
    {
    };

    Client(int f)
        : fd(f),
          pass_ok(false),
          registered(false),
          capActive(false),
          capEchoMessage(false)
    {
    }
};

#endif
