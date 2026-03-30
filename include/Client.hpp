/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Client.hpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:44:38 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/30 19:53:12 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */


#ifndef CLIENT_HPP
# define CLIENT_HPP

# include <string>   //for nick/user/buffers.

// A simple data container for one connected user.
struct Client
{
    int fd;     //socket file descriptor for this client.

    bool pass_ok; // True if PASS was accepted (later: add password).
    bool registered; // True once NICK + USER (and PASS) are valid.

    bool capActive;
    bool capEchoMessage;

    std::string nick; // Client nickname (NICK command).
    std::string user; // Username/login (USER command).
    std::string realname; // Realname field from USER command.

    std::string inbuf; // INPUT BUFFER: stores partial bytes until we see "\r\n".
    std::string outbuf; // OUTPUT BUFFER: queued bytes to send later (Week 2).

    Client() // Default constructor: used when we create empty clients.
        : fd(-1), // if no valid socket yet.
          pass_ok(false),  // Not authenticated yet.
          registered(false), // Not registered yet.
          capActive(false),  //CAP
          capEchoMessage(false) //CAP
    {
    };

    Client(int f) // when we accept() a new fd.
        : fd(f), // Store the accepted socket.
          pass_ok(false),
          registered(false),
          capActive(false),
          capEchoMessage(false)
    {
    }
};

#endif
