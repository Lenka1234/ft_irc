/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   ServerState.hpp                                    :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:45:08 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/20 12:15:28 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */


#ifndef SERVERSTATE_HPP
# define SERVERSTATE_HPP

# include <map>
# include <string>
# include "Client.hpp"
# include "Channel.hpp"

struct ServerState
{
    std::map<int, Client> clients;
    std::map<std::string, Channel> channels;
    bool hasClient(int fd) const;
    Client* getClient(int fd);
    Client*  findClientByNick(const std::string& nick);
    Channel* getChannel(const std::string& name);

    void removeClientFromAllChannels(int fd);

    Channel& getOrCreateChannel(const std::string& name);

    bool addMember(Channel& ch, int fd);
    bool removeMember(Channel& ch, int fd);

    bool setOperator(Channel& ch, int fd, bool value);
};

#endif
