#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <Windows.h>
#include <list>
#include <cinttypes>
#include <random>
#include "sqlite3.h"
#include <vector>
#pragma comment(lib, "ws2_32.lib")

std::mutex coutMutex;
std::list<SOCKET> clients;
constexpr int port = 27015;
sqlite3* db = nullptr;
using db_int = int32_t;

std::vector<std::string> colors{
	"\033[37m",
	"\033[31m",
	"\033[32m",
	"\033[33m",
	"\033[34m",
	"\033[35m",
	"\033[36m",
	"\033[97m",
	"\033[90m",
	"\033[91m",
	"\033[92m",
	"\033[93m",
	"\033[94m",
	"\033[95m",
	"\033[96m",
};
std::vector<std::string> styles{
	"\033[22;23;24;27;29;55m",
	"\033[1m",
	"\033[4m",
	"\033[7m",
	"\033[9m",
	"\033[53m",
	"\033[3m",
	"\033[1;4m",
	"\033[1;4;7;9;53;3m"
};
inline std::string reset_opts = "\033[0m";
std::random_device rd;
std::mt19937 gen(rd());
std::uniform_int_distribution<int> rand_color(0, colors.size()-1);
std::uniform_int_distribution<int> rand_style(0, styles.size()-1);

db_int hash(const std::string& str) {
	db_int result = 2166136261;
	for (size_t i = 0; i < str.size(); i++) {
		unsigned char c = str[i];
		result ^= c;
		result *= 16777619;
	}
	return result;
}

db_int countUsers() {
	const char* query = "SELECT COUNT(*) FROM Users;";
	sqlite3_stmt* stmt = nullptr;

	if (sqlite3_prepare_v2(db, query, -1, &stmt, nullptr) != SQLITE_OK) {
		std::cerr << "countUsers: " << sqlite3_errmsg(db) << std::endl;
		return 0;
	}

	db_int count = 0;
	while (sqlite3_step(stmt) == SQLITE_ROW) {
		count = sqlite3_column_int(stmt, 0);
	}

	sqlite3_finalize(stmt);
	return count;
}

bool hasUser(const std::string& name, db_int& password, db_int& id, db_int& color, db_int& style) {
	const char* query = "SELECT Id, PasswordHash, Color, Style FROM Users WHERE Name = ?;";
	sqlite3_stmt* stmt = nullptr;

	if (sqlite3_prepare_v2(db, query, -1, &stmt, nullptr) != SQLITE_OK) {
		std::cerr << "hasUser: " << sqlite3_errmsg(db) << std::endl;
		return false;
	}
	sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);

	bool result = false;
	while (sqlite3_step(stmt) == SQLITE_ROW) {
		result = true;
		id = sqlite3_column_int(stmt, 0);
		password = sqlite3_column_int(stmt, 1);
		color = sqlite3_column_int(stmt, 2);
		style = sqlite3_column_int(stmt, 3);
	}

	sqlite3_finalize(stmt);
	return result;
}

void getColorStyle(db_int id, db_int& color, db_int& style) {
	const char* query = "SELECT Color, Style FROM Users WHERE Id = ?;";
	sqlite3_stmt* stmt = nullptr;

	if (sqlite3_prepare_v2(db, query, -1, &stmt, nullptr) != SQLITE_OK) {
		std::cerr << "getColorStyle: " << sqlite3_errmsg(db) << std::endl;
		return;
	}
	sqlite3_bind_int(stmt, 1, id);

	while (sqlite3_step(stmt) == SQLITE_ROW) {
		color = sqlite3_column_int(stmt, 0);
		style = sqlite3_column_int(stmt, 1);
	}

	sqlite3_finalize(stmt);
}

void addUser(const std::string& name, db_int passwordhash, db_int& color, db_int& style) {
	const char* sql = "INSERT INTO Users (Name, PasswordHash, Color, Style) VALUES (?, ?, ?, ?);";
	sqlite3_stmt* stmt = nullptr;

	if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
		std::cerr << "addUser: " << sqlite3_errmsg(db) << std::endl;
		return;
	}
	color = rand_color(gen);
	style = rand_style(gen);
	style = rand_style(gen);
	sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_int(stmt, 2, passwordhash);
	sqlite3_bind_int(stmt, 3, color);
	sqlite3_bind_int(stmt, 4, style);

	if (sqlite3_step(stmt) != SQLITE_DONE) {
		std::cerr << "addUser: " << sqlite3_errmsg(db) << std::endl;
	}

	sqlite3_finalize(stmt);
}

void setActive(db_int id, bool active) {
	const char* sql = "UPDATE Users SET IsActive = ? WHERE Id = ?;";
	sqlite3_stmt* stmt = nullptr;

	if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
		std::cerr << "setActive: " << sqlite3_errmsg(db) << std::endl;
		return;
	}
	sqlite3_bind_int(stmt, 1, static_cast<db_int>(active));
	sqlite3_bind_int(stmt, 2, id);

	if (sqlite3_step(stmt) != SQLITE_DONE) {
		std::cerr << "setActive: " << sqlite3_errmsg(db) << std::endl;
	}

	sqlite3_finalize(stmt);
}

void setUsing(db_int id, bool value) {
	const char* sql = "UPDATE Users SET InUsing = ? WHERE Id = ?;";
	sqlite3_stmt* stmt = nullptr;

	if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
		std::cerr << "setUsing: " << sqlite3_errmsg(db) << std::endl;
		return;
	}
	sqlite3_bind_int(stmt, 1, static_cast<db_int>(value));
	sqlite3_bind_int(stmt, 2, id);

	if (sqlite3_step(stmt) != SQLITE_DONE) {
		std::cerr << "setUsing: " << sqlite3_errmsg(db) << std::endl;
	}

	sqlite3_finalize(stmt);
}

bool isUsing(const std::string& name) {
	const char* query = "SELECT InUsing FROM Users WHERE Name = ?;";
	sqlite3_stmt* stmt = nullptr;

	if (sqlite3_prepare_v2(db, query, -1, &stmt, nullptr) != SQLITE_OK) {
		std::cerr << "isUsing: " << sqlite3_errmsg(db) << std::endl;
		return false;
	}
	sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);

	bool result = false;
	while (sqlite3_step(stmt) == SQLITE_ROW) {
		result = sqlite3_column_int(stmt, 0);
	}

	sqlite3_finalize(stmt);
	return result;
}

void HandleClient(SOCKET clientSocket) {
	char recvBuffer[512];
	int bytesReceived;
	std::string status_packet;

	bytesReceived = recv(clientSocket, recvBuffer, sizeof(recvBuffer) - 1, 0);
	std::string username = "Неизвестный";
	std::string password;
	std::string userInfo;
	db_int id = 0;
	db_int color_index = 0;
	db_int style_index = 0;
	int password_attempts = 3;
	if (bytesReceived > 0) {
		recvBuffer[bytesReceived] = 0;
		userInfo = recvBuffer;

		int pos = userInfo.find('\n');
		username = userInfo.substr(0, pos);
		password = userInfo.substr(pos + 1);

		if (isUsing(username)) {
			status_packet = "user_dublication_detected";
			send(clientSocket, status_packet.c_str(), status_packet.size(), 0);
			clients.remove(clientSocket);
			closesocket(clientSocket);
			return;
		}

		db_int db_password_hash = 0;
		if (hasUser(username, db_password_hash, id, color_index, style_index)) {
			if (hash(password) != db_password_hash) {
				bool success = false;
				status_packet = "auth_wrong_password";
				for (int i = 0; i < password_attempts; i++) {
					send(clientSocket, status_packet.c_str(), status_packet.size(), 0);
					bytesReceived = recv(clientSocket, recvBuffer, sizeof(recvBuffer) - 1, 0);
					if (bytesReceived <= 0) {
						{
							std::lock_guard<std::mutex> lock(coutMutex);
							std::cout << "Пользователь \"" << username << "\" отключился во время ввода пароля" << std::endl;
						}
						clients.remove(clientSocket);
						return;
					}
					recvBuffer[bytesReceived] = 0;
					password = recvBuffer;
					if (hash(password) == db_password_hash) {
						success = true;
						break;
					}
				}
				if (!success) {
					{
						std::lock_guard<std::mutex> lock(coutMutex);
						std::cout << "У пользователя \"" << username << "\" истекли " << password_attempts << " попыток для входа" << std::endl;
					}
					status_packet = "auth_attempts_expired";
					send(clientSocket, status_packet.c_str(), status_packet.size(), 0);
					clients.remove(clientSocket);
					closesocket(clientSocket);
					return;
				}
			}
			status_packet = "auth_success";
			send(clientSocket, status_packet.c_str(), status_packet.size(), 0);
		}
		else {
			addUser(username, hash(password), color_index, style_index);
			status_packet = "reg_success";
			send(clientSocket, status_packet.c_str(), status_packet.size(), 0);
		}

		if (color_index < 0 || color_index >= colors.size())
			color_index = 0;
		if (style_index < 0 || style_index >= styles.size())
			style_index = 0;
		setActive(id, true);
		setUsing(id, true);
		std::lock_guard<std::mutex> lock(coutMutex);
		std::cout << "Пользователь \"" << username << "\" подключился" << std::endl;
	}

	do {
		bytesReceived = recv(clientSocket, recvBuffer, sizeof(recvBuffer) - 1, 0);
		if (bytesReceived > 0) {
			recvBuffer[bytesReceived] = 0;
			std::string responce = "[" + username + "] " + recvBuffer;
			{
				std::lock_guard<std::mutex> lock(coutMutex);
				std::cout <<
					colors[color_index] <<
					styles[style_index] <<
					std::string(username.size(), ' ') <<
					"[" << username << "]:" <<
					std::string(bytesReceived, ' ') <<
					recvBuffer <<
					reset_opts <<
					std::endl;
			}

			for (auto client : clients)
			{
				if (client == clientSocket)
				{
					continue;
				}
				int sendResult = send(client, responce.c_str(), responce.size(), 0);
				if (sendResult == SOCKET_ERROR) {
					std::cerr << "Send failed with error " << sendResult << std::endl;
				}
			}

			std::string response = "[" + username + "]: " + recvBuffer;
		}
		else if (bytesReceived == 0) {
			{
				std::lock_guard<std::mutex> lock(coutMutex);
				std::cout << "Пользователь \"" << username << "\" отключился" << std::endl;
			}
			setActive(id, false);
			setUsing(id, false);
			clients.remove(clientSocket);
			closesocket(clientSocket);
		}
		else {
			{
				std::lock_guard<std::mutex> lock(coutMutex);
				std::cerr << "Recv failed: " << WSAGetLastError() << std::endl;
			}
			clients.remove(clientSocket);
			setActive(id, false);
			setUsing(id, false);
		}
	} while (bytesReceived > 0);

	closesocket(clientSocket);
}

int main() {
	SetConsoleOutputCP(CP_UTF8);
	SetConsoleCP(CP_UTF8);

	/*
	std::cout << "Debug colors:" << std::endl;
	for (size_t i = 0; i < colors.size(); i++) {
		std::cout << colors[i] << "Test color" << reset_opts << std::endl;
	}
	std::cout << "Debug styles:" << std::endl;
	for (size_t i = 0; i < styles.size(); i++) {
		std::cout << styles[i] << "Test style" << reset_opts << std::endl;
	}*/

	if (sqlite3_open("users.db", &db) != SQLITE_OK) {
		std::cerr << "Database creating error: " << sqlite3_errmsg(db) << std::endl;
		return 1;
	}

	char* errmsg = nullptr;

	const char* setupSql = "CREATE TABLE IF NOT EXISTS Users (Id INTEGER PRIMARY KEY AUTOINCREMENT, Name TEXT NOT NULL UNIQUE, PasswordHash INTEGER NOT NULL, IsActive INTEGER DEFAULT 0, InUsing INTEGER DEFAULT 0, Color INTEGER DEFAULT 0, Style INTEGER DEFAULT 0);";
	if (sqlite3_exec(db, setupSql, nullptr, nullptr, &errmsg) != SQLITE_OK) {
		std::cerr << "Database setup error (step 1): " << errmsg << std::endl;
		sqlite3_free(errmsg);
		sqlite3_close(db);
		return 1;
	}

	const char* resetSql = "UPDATE Users SET IsActive = 0, InUsing = 0;";
	if (sqlite3_exec(db, resetSql, nullptr, nullptr, &errmsg) != SQLITE_OK) {
		std::cerr << "Database setup error (step 2): " << errmsg << std::endl;
		sqlite3_free(errmsg);
		sqlite3_close(db);
		return 1;
	}

	WSADATA wsaData;
	int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
	if (result != 0) {
		std::cerr << "WSAStartup failed: " << result << std::endl;
		return 1;
	}

	SOCKET listenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (listenSocket == INVALID_SOCKET) {
		std::cerr << "Socket failed: " << WSAGetLastError() << std::endl;
		WSACleanup();
		return 1;
	}

	sockaddr_in serverAddr;
	serverAddr.sin_family = AF_INET;
	serverAddr.sin_addr.s_addr = INADDR_ANY;
	serverAddr.sin_port = htons(port);

	result = bind(listenSocket, (sockaddr*)&serverAddr, sizeof(serverAddr));
	if (result == SOCKET_ERROR) {
		std::cerr << "Bind failed: " << WSAGetLastError() << std::endl;
		closesocket(listenSocket);
		WSACleanup();
		return 1;
	}

	result = listen(listenSocket, SOMAXCONN);
	if (result == SOCKET_ERROR) {
		std::cerr << "Listen failed: " << WSAGetLastError() << std::endl;
		closesocket(listenSocket);
		WSACleanup();
		return 1;
	}

	std::cout << "Сервер открыт с портом " << port << "..." << std::endl;

	while (true) {
		SOCKET clientSocket = accept(listenSocket, NULL, NULL);
		if (clientSocket == INVALID_SOCKET) {
			std::cerr << "Accept failed: " << WSAGetLastError() << std::endl;
			continue;
		}
		{
			clients.push_back(clientSocket);
		}
		std::thread clientThread(HandleClient, clientSocket);

		clientThread.detach();
	}

	closesocket(listenSocket);
	WSACleanup();
	sqlite3_close(db);

	return 0;
}
// фишка: стиль сообщений