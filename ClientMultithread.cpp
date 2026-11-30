#include <iostream>
#include <limits>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>
#include <Windows.h>
#include <thread>
#include <mutex>
#include <conio.h>
#include <vector>

constexpr auto max_streamsize = (std::numeric_limits<std::streamsize>::max)();

#pragma comment(lib, "ws2_32.lib")
//std::string server_ip = "192.168.55.47"; - для колледжа
std::string server_ip = "192.168.31.62";
int port = 27015;
std::mutex coutMutex;
//bool do_output = true;
std::vector<std::string> messages;

void ReceiveLoop(SOCKET connectSocket) {
	char recvBuffer[512]{};
	int bytesReceived;

	while (true) {
		bytesReceived = recv(connectSocket, recvBuffer, sizeof(recvBuffer)-1, 0);
		if (bytesReceived > 0) {
			recvBuffer[bytesReceived] = 0;
			std::lock_guard<std::mutex> lock(coutMutex);
			//if (do_output) {
			//	std::cout << recvBuffer << std::endl;
			//}
			//else {
			messages.emplace_back(recvBuffer);
			//}
		}
		else if (bytesReceived == 0) {
			std::lock_guard<std::mutex> lock(coutMutex);
			std::cout << "Разорвано соединение с сервером" << std::endl;
			break;
		}
		else {
			std::lock_guard<std::mutex> lock(coutMutex);
			std::cerr << "recv failed: " << WSAGetLastError() << std::endl;
			break;
		}
	}
}


int main() {
	SetConsoleOutputCP(CP_UTF8);
	SetConsoleCP(CP_UTF8);

	char r = 0;
	std::cout << "Хотите ввести ip сервера? [y/n]: ";
	r = tolower(_getch());
	std::cout << r << std::endl;
	if (r == 'y') {
		std::cout << "Введите ip сервера: ";
		std::getline(std::cin, server_ip);
	}
	std::cout << "Хотите ввести порт сервера? [y/n]: ";
	r = tolower(_getch());
	std::cout << r << std::endl;
	if (r == 'y') {
		std::cout << "Введите порт сервера: ";
		if (std::cin.peek() == '\n') {
			std::cin.ignore(max_streamsize, '\n');
		}
		std::cin >> port;
	}

	WSADATA wsaData;
	int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
	if (result != 0) {
		std::cerr << "WSAStartup failed: " << result << std::endl;
		return 1;
	}

	SOCKET connectSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (connectSocket == INVALID_SOCKET) {
		std::cerr << "socket failed: " << WSAGetLastError() << std::endl;
		WSACleanup();
		return 1;
	}

	sockaddr_in serverAddr;
	serverAddr.sin_family = AF_INET;
	serverAddr.sin_port = htons(port);
	inet_pton(AF_INET, server_ip.c_str(), &serverAddr.sin_addr);

	result = connect(connectSocket, (sockaddr*)&serverAddr, sizeof(serverAddr));
	if (result == SOCKET_ERROR) {
		std::cerr << "connect failed: " << WSAGetLastError() << std::endl;
		closesocket(connectSocket);
		WSACleanup();
		return 1;
	}

	std::cout << "Подключено к серверу!" << std::endl;
	std::cout << "Сервер: ip: " << server_ip << "; порт: " << port << std::endl;

	std::string username;
	std::cout << "Введите ваше имя: ";
	std::getline(std::cin, username);
	std::string password;
	std::cout << "Введите пароль: ";
	std::getline(std::cin, password);

	std::string userInfo = username + "\n" + password;

	int nameSendResult = send(connectSocket, userInfo.c_str(), (int)userInfo.size(), 0);
	if (nameSendResult == SOCKET_ERROR) {
		std::cerr << "send failed: " << WSAGetLastError() << std::endl;
		closesocket(connectSocket);
		WSACleanup();
		return 1;
	}

	bool success = true;
	char recvBuffer[512]{};
	int bytesReceived;
	std::string message;
	while (true) {
		bytesReceived = recv(connectSocket, recvBuffer, sizeof(recvBuffer) - 1, 0);
		if (bytesReceived > 0) {
			recvBuffer[bytesReceived] = 0;
			message = recvBuffer;
			if (message == "reg_success") {
				std::cout << "Регистрация успешна" << std::endl;
				break;
			}
			if (message == "auth_success") {
				std::cout << "Авторизация успешна" << std::endl;
				break;
			}
			if (message == "auth_wrong_password") {
				std::cout << "Неправильный пароль. Введите ещё раз: ";
				std::getline(std::cin, password);
				send(connectSocket, password.c_str(), (int)password.size(), 0);
			}
			if (message == "auth_attempts_expired") {
				std::cout << "Количество попыток входа истекло" << std::endl;
				success = false;
				break;
			}
			if (message == "user_dublication_detected") {
				std::cout << "Дубликация пользователя" << std::endl;
				success = false;
				break;
			}
		}
		else if (bytesReceived == 0) {
			std::cout << "\nНеизвестный формат данных" << std::endl;
			success = false;
			break;
		}
	}

	if (success) {
		std::thread receiveThread(ReceiveLoop, connectSocket);
		receiveThread.detach();
		std::cout << "Введите сообщение (или '\\exit' для выхода): ";
		std::string message;
		while (true) {
			{
				std::lock_guard<std::mutex> lock(coutMutex);
				//do_output = false;
				std::getline(std::cin, message);
				//do_output = true;
				for (size_t i = 0; i < messages.size(); i++) {
					std::cout << messages[i] << std::endl;
				}
				messages.clear();
				if (message == "\\exit") {
					break;
				}
			}

			int sendResult = send(connectSocket, message.c_str(), (int)message.size(), 0);
			if (sendResult == SOCKET_ERROR) {
				std::cerr << "send failed: " << WSAGetLastError() << std::endl;
				break;
			}
		}
	}

	closesocket(connectSocket);
	WSACleanup();
	return 0;
}
