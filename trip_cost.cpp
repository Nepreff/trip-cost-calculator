
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <limits>
#include <iomanip>
#include <cmath>
#ifdef _WIN32
#define NOMINMAX   // иначе windows.h ломает std::numeric_limits<...>::max()
#include <windows.h>
#endif

// ---------- Топливо ----------
enum class FuelType { AI92, AI95, Diesel, Gas };

std::string fuelName(FuelType t) {
    switch (t) {
        case FuelType::AI92:   return "АИ-92";
        case FuelType::AI95:   return "АИ-95";
        case FuelType::Diesel: return "ДТ";
        case FuelType::Gas:    return "Газ";
    }
    return "?";
}

double defaultFuelPrice(FuelType t) {   // тг/л, ориентировочно
    switch (t) {
        case FuelType::AI92:   return 210.0;
        case FuelType::AI95:   return 270.0;
        case FuelType::Diesel: return 295.0;
        case FuelType::Gas:    return 115.0;
    }
    return 0;
}

// Выравнивание текста по ширине с учётом кириллицы:
size_t utf8Length(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;   // считаем только первые байты символов
    return n;
}

std::string padRight(const std::string& s, size_t width) {
    size_t len = utf8Length(s);
    return len >= width ? s + " " : s + std::string(width - len, ' ');
}

// ---------- Автомобиль ----------
class Car {
public:
    std::string name;
    double cityConsumption;     // л/100 км в городе
    double highwayConsumption;  // л/100 км на трассе
    double tankVolume;          // л
    FuelType fuel;

    Car(std::string n, double city, double hwy, double tank, FuelType f)
        : name(std::move(n)), cityConsumption(city), highwayConsumption(hwy),
          tankVolume(tank), fuel(f) {}

    // Средний расход с учётом доли городской езды (0..1)
    double consumption(double cityShare) const {
        return cityConsumption * cityShare + highwayConsumption * (1.0 - cityShare);
    }
};

// ---------- Поездка ----------
class Trip {
public:
    double distance;    // км в одну сторону
    bool roundTrip;
    double cityShare;   // доля пути по городу (0..1)
    int passengers;
    double extraCosts;  // платные дороги, парковка, тг

    Trip(double d, bool r, double city, int p, double extra)
        : distance(d), roundTrip(r), cityShare(city), passengers(p), extraCosts(extra) {}

    double totalDistance() const { return roundTrip ? distance * 2 : distance; }
};

// ---------- Результат и расчёт ----------
struct TripResult {
    std::string carName;
    double distance;
    double fuelLiters;
    double fuelCost;
    double totalCost;
    double perPerson;
    int refuels;
};

class TripCalculator {
public:
    // В комментариях указаны номера формул из пояснительной записки
    static TripResult calculate(const Car& car, const Trip& trip,
                                double fuelPrice) {
        TripResult r;
        r.carName    = car.name;
        r.distance   = trip.totalDistance();              // (1.1)
        double q     = car.consumption(trip.cityShare);   // (1.2)
        r.fuelLiters = r.distance * q / 100.0;            // (1.3)
        r.fuelCost   = r.fuelLiters * fuelPrice;          // (1.4)
        r.totalCost  = r.fuelCost + trip.extraCosts;      // (1.5)
        r.perPerson  = r.totalCost / trip.passengers;     // (1.6)
        // (1.7): стартуем с полным баком
        r.refuels = r.fuelLiters <= car.tankVolume ? 0
            : static_cast<int>((r.fuelLiters - 1e-9) / car.tankVolume);
        return r;
    }
};

// ---------- Ввод с проверкой ----------
void clearInput() {
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

double readDouble(const std::string& prompt, double minV, double maxV) {
    double x;
    while (true) {
        std::cout << prompt;
        if (std::cin >> x && x >= minV && x <= maxV) { clearInput(); return x; }
        std::cout << std::defaultfloat << std::setprecision(10)   // сброс формата таблиц
                  << "  Ошибка: введите число от " << minV << " до " << maxV << ".\n";
        clearInput();
    }
}

int readInt(const std::string& prompt, int minV, int maxV) {
    double x;
    while (true) {
        std::cout << prompt;
        if (std::cin >> x && x >= minV && x <= maxV && x == std::floor(x)) {
            clearInput();
            return static_cast<int>(x);
        }
        std::cout << "  Ошибка: введите целое число от " << minV << " до " << maxV << ".\n";
        clearInput();
    }
}

bool readYesNo(const std::string& prompt) {
    while (true) {
        std::cout << prompt << " (1 - да, 0 - нет): ";
        int x;
        if (std::cin >> x && (x == 0 || x == 1)) { clearInput(); return x == 1; }
        std::cout << "  Ошибка: введите 1 или 0.\n";
        clearInput();
    }
}

std::string readLine(const std::string& prompt) {
    std::string s;
    while (s.empty()) {
        std::cout << prompt;
        std::getline(std::cin, s);
    }
    return s;
}

// ---------- Приложение ----------
class App {
    std::vector<Car> cars;
    std::vector<TripResult> history;
    const std::string historyFile = "history.txt";

public:
    App() {
        cars.emplace_back("Lada Vesta",      9.1, 5.9, 55, FuelType::AI92);
        cars.emplace_back("Hyundai Solaris", 8.0, 5.2, 50, FuelType::AI92);
        cars.emplace_back("Toyota Camry",    9.9, 5.8, 60, FuelType::AI95);
        cars.emplace_back("Kia Sportage (дизель)", 7.8, 5.4, 62, FuelType::Diesel);
        loadHistory();
    }

    void run() {
        while (true) {
            std::cout << "\n===== Расчёт стоимости поездки =====\n"
                      << "1. Рассчитать поездку\n"
                      << "2. Сравнить автомобили\n"
                      << "3. Список автомобилей\n"
                      << "4. Добавить автомобиль\n"
                      << "5. История поездок\n"
                      << "6. Очистить историю\n"
                      << "0. Выход\n";
            int choice = readInt("Выберите пункт: ", 0, 6);
            switch (choice) {
                case 1: calculateTrip(); break;
                case 2: compareCars();   break;
                case 3: showCars();      break;
                case 4: addCar();        break;
                case 5: showHistory();   break;
                case 6: clearHistory();  break;
                case 0: std::cout << "До свидания!\n"; return;
            }
        }
    }

private:
    void showCars() const {
        std::cout << "\n№  Автомобиль                 Город  Трасса  Бак  Топливо\n";
        for (size_t i = 0; i < cars.size(); ++i) {
            const Car& c = cars[i];
            std::cout << padRight(std::to_string(i + 1), 3) << padRight(c.name, 27)
                      << std::fixed << std::setprecision(1)
                      << std::setw(5) << c.cityConsumption
                      << std::setw(8) << c.highwayConsumption
                      << std::setw(5) << std::setprecision(0) << c.tankVolume
                      << "  " << fuelName(c.fuel) << "\n";
        }
    }

    const Car& chooseCar() const {
        showCars();
        int i = readInt("Номер автомобиля: ", 1, static_cast<int>(cars.size()));
        return cars[i - 1];
    }

    FuelType chooseFuel() const {
        std::cout << "Тип топлива: 1 - АИ-92, 2 - АИ-95, 3 - ДТ, 4 - Газ\n";
        int f = readInt("Выбор: ", 1, 4);
        return static_cast<FuelType>(f - 1);
    }

    void addCar() {
        std::string name = readLine("Название: ");
        double city = readDouble("Расход в городе (л/100 км): ", 1, 50);
        double hwy  = readDouble("Расход на трассе (л/100 км): ", 1, 50);
        double tank = readDouble("Объём бака (л): ", 10, 200);
        FuelType f  = chooseFuel();
        cars.emplace_back(name, city, hwy, tank, f);
        std::cout << "Автомобиль добавлен.\n";
    }

    Trip readTrip() const {
        double dist  = readDouble("Расстояние в одну сторону (км): ", 0.1, 50000);
        bool round   = readYesNo("Туда и обратно?");
        double city  = readDouble("Какой процент пути по городу (0-100): ", 0, 100) / 100.0;
        int people   = readInt("Количество человек: ", 1, 50);
        double extra = readDouble("Доп. расходы: платные дороги, парковка (тг): ", 0, 1e7);
        return Trip(dist, round, city, people, extra);
    }

    double readPrice(FuelType f) const {
        std::cout << "Цена " << fuelName(f) << " по умолчанию: "
                  << defaultFuelPrice(f) << " тг/л\n";
        if (readYesNo("Использовать её?")) return defaultFuelPrice(f);
        return readDouble("Цена топлива (тг/л): ", 1, 1000);
    }

    static void printResult(const TripResult& r) {
        std::cout << std::fixed << std::setprecision(2)
                  << "\n--- Результат: " << r.carName << " ---\n"
                  << "Общее расстояние: " << r.distance   << " км\n"
                  << "Нужно топлива:    " << r.fuelLiters << " л\n"
                  << "Дозаправок:       " << r.refuels    << "\n"
                  << "Топливо:          " << r.fuelCost   << " тг\n"
                  << "ИТОГО:            " << r.totalCost  << " тг\n"
                  << "На человека:      " << r.perPerson  << " тг\n";
    }

    void calculateTrip() {
        const Car& car = chooseCar();
        Trip trip = readTrip();
        double price = readPrice(car.fuel);
        TripResult r = TripCalculator::calculate(car, trip, price);
        printResult(r);
        history.push_back(r);
        saveHistory();
    }

    void compareCars() {
        std::cout << "Введите параметры поездки, она будет посчитана для всех машин.\n";
        Trip trip = readTrip();
        std::cout << "\nАвтомобиль                 Литры    Итого, тг  На чел., тг\n";
        size_t best = 0;
        std::vector<TripResult> results;
        for (size_t i = 0; i < cars.size(); ++i) {
            results.push_back(TripCalculator::calculate(cars[i], trip, defaultFuelPrice(cars[i].fuel)));
            const TripResult& r = results.back();
            std::cout << padRight(r.carName, 27)
                      << std::fixed << std::setprecision(2)
                      << std::setw(6) << r.fuelLiters
                      << std::setw(14) << r.totalCost
                      << std::setw(14) << r.perPerson << "\n";
            if (r.totalCost < results[best].totalCost) best = i;
        }
        std::cout << "Самый выгодный вариант: " << results[best].carName << "\n"
                  << "(цены топлива по умолчанию)\n";
    }

    void showHistory() const {
        if (history.empty()) { std::cout << "История пуста.\n"; return; }
        for (size_t i = 0; i < history.size(); ++i) {
            const TripResult& r = history[i];
            std::cout << std::fixed << std::setprecision(2)
                      << i + 1 << ". " << r.carName << ": " << r.distance << " км, "
                      << r.fuelLiters << " л, " << r.totalCost << " тг ("
                      << r.perPerson << " на чел.)\n";
        }
    }

    void clearHistory() {
        history.clear();
        saveHistory();
        std::cout << "История очищена.\n";
    }

    // Формат строки: имя;км;литры;топливо;итого;на_чел;заправки
    void saveHistory() const {
        std::ofstream out(historyFile);
        for (const auto& r : history)
            out << r.carName << ';' << r.distance << ';' << r.fuelLiters << ';'
                << r.fuelCost << ';' << r.totalCost << ';' << r.perPerson << ';'
                << r.refuels << '\n';
    }

    void loadHistory() {
        std::ifstream in(historyFile);
        std::string line;
        while (std::getline(in, line)) {
            std::stringstream ss(line);
            TripResult r;
            std::string field;
            try {
                std::getline(ss, r.carName, ';');
                std::getline(ss, field, ';'); r.distance   = std::stod(field);
                std::getline(ss, field, ';'); r.fuelLiters = std::stod(field);
                std::getline(ss, field, ';'); r.fuelCost   = std::stod(field);
                std::getline(ss, field, ';'); r.totalCost  = std::stod(field);
                std::getline(ss, field, ';'); r.perPerson  = std::stod(field);
                std::getline(ss, field, ';'); r.refuels    = std::stoi(field);
                history.push_back(r);
            } catch (...) { /* пропускаем повреждённые строки */ }
        }
    }
};

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    App app;
    app.run();
    return 0;
}
