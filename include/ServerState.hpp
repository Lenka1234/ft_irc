/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   ServerState.hpp                                    :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:45:08 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/13 16:36:27 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */


#ifndef SERVERSTATE_HPP
# define SERVERSTATE_HPP

# include <map>// For fd->Client and name->Channel maps.
# include <string> // For channel names.
# include "Client.hpp" 
# include "Channel.hpp" 

struct ServerState// Holds everything the server knows.
{
    // All connected clients: fd -> Client.
    std::map<int, Client> clients; 
    std::map<std::string, Channel> channels;       
    bool hasClient(int fd) const; //if fd exists in clients.
    Client* getClient(int fd); // Returns pointer to Client or NULL.
    Client*  findClientByNick(const std::string& nick);//scan clients for nick.
    Channel* getChannel(const std::string& name);// return channel or NULL.

    void removeClientFromAllChannels(int fd);// remove fd from every channel.

    Channel& getOrCreateChannel(const std::string& name); //find channel or create it.

    bool addMember(Channel& ch, int fd);// Add client to channel membership.
    bool removeMember(Channel& ch, int fd);// Remove client from channel membership.

    bool setOperator(Channel& ch, int fd, bool value); // Set/unset operator flag.
};

#endif 