#include <iostream>
#include <queue>
#include <functional>
#include <vector>
#include <thread>
#include <cstdlib>
#include <ctime>
#include <cmath>
#include <locale>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <atomic>

#define N 40000
#define iter 7000
#define accur 0.00000001

using namespace std;

class ThreadPool {
public:
    ThreadPool(size_t NumThreads) {
        for (size_t i = 0; i < NumThreads; ++i) {
            threads.emplace_back([this]() {
                while (true) {
                    function<void()> task;
                    {
                        unique_lock<mutex> lock(mtx);
                        cv.wait(lock, [this]() { return !tasks.empty() || stop; });
                        if (stop && tasks.empty())
                            return;
                        task = move(tasks.front());
                        tasks.pop();
                    }
                    task();
                }
            });
        }
    }

    void enqueueTask(function<void()> task) {
        {
            lock_guard<mutex> lock(mtx);
            tasks.push(move(task));
        }
        cv.notify_one();
    }

    void shutdown() {
        {
            lock_guard<mutex> lock(mtx);
            stop = true;
        }
        cv.notify_all();
        for (auto& thread : threads) {
            if (thread.joinable())
                thread.join();
        }
    }

private:
    vector<thread> threads;
    queue<function<void()>> tasks;
    mutex mtx;
    condition_variable cv;
    bool stop = false;
};

void waitForThreads();
void rez2(vector<vector<double>>& A, vector<double>& b, vector<double>& x);
void printArray(vector<vector<double>>& A);
void printCSR(vector<double>& Values, vector<int>& Cols, vector<int>& RowPtr);
void printVectorX(vector<double>& vec);
void generateM_V(vector<vector<double>>& arr, vector<double>& vecB);
void conv2CSR(vector<vector<double>>& arr, vector<double>& Values, vector<int>& Cols,
               vector<int>& RowPtr, int startRow, int endRow);
void solver(vector<double>& vecX, vector<double>& vecB, vector<double>& Values,
             vector<int>& Cols, vector<int>& RowPtr, int startRow, int endRow);

mutex mtx;
condition_variable cv;\
const int NumThreads = thread::hardware_concurrency();
atomic<int> readyCount(0);
atomic<int> countThreads(NumThreads);
int RowsInThread;

int main()
{
    using namespace chrono;
    setlocale(LC_ALL, "russian");

    RowsInThread = N / NumThreads;

    cout << "Количество потоков:" << NumThreads << endl;
    cout << "Количество строк в потоке:" << RowsInThread << endl;

    vector<vector<double>> A(N, vector<double>(N));
    vector<double> x(N, 0), b(N);

    generateM_V(A,b);

    auto start = high_resolution_clock::now();

    ThreadPool pool(NumThreads);
    for (int i = 0; i < NumThreads; ++i){
        int startRow = i *  RowsInThread;
        int endRow = (i + 1) *  RowsInThread;
        pool.enqueueTask([&, startRow, endRow]() {
            vector<double> Values;
            vector<int> RowPtr(RowsInThread + 1), Cols;

            conv2CSR(A, Values, Cols, RowPtr, startRow, endRow);
            solver(x, b, Values, Cols, RowPtr, startRow, endRow);
    });
    }

    pool.shutdown();

    auto end = high_resolution_clock::now();
    auto duration = duration_cast<seconds>(end - start);

    printf("\nСистема решалась: %lld секунд\n", duration.count());
   /* printf("Вектор X\n");
    printVectorX(x);
    printf("Невязка\n");
    rez2(A, b, x);
    printVectorX(b);*/

    return 0;
}
void generateM_V(vector<vector<double>>& arr, vector<double>& vecB) {
    srand(time(0));
    for (int i = 0; i < N; i++) {
        vecB[i] = i + 1;
        for (int j = 0; j < N; j++) {
            if (i == j)
                arr[i][j] = 5.0;
            else if (fabs(i - j) < 2)
                arr[i][j] = 1.0 / (fabs(i - j) + 1);
            else {
                int chance = rand() % 100 + 1;
                arr[i][j] = (chance <= 10) ? 1.0 / (fabs(i - j) + 1) : 0;
            }
        }
    }
}

void waitForThreads() {
    unique_lock<mutex> lock(mtx);
    readyCount++;
    if (readyCount < countThreads) {
        cv.wait(lock);
    } else {
        readyCount = 0;
        cv.notify_all();
    }
}

void solver(vector<double>& vecX, vector<double>& vecB,
             vector<double>& Values, vector<int>& Cols,
             vector<int>& RowPtr, int startRow, int endRow) {
    for (int k = 0; k < iter; k++) {
        waitForThreads();
        double diff = 0;
        int conv = 0;
        for (int i = 0; i < RowsInThread; i++) {
            double sum = 0;
            double diagElem = 0;
            for (int j = RowPtr[i]; j < RowPtr[i + 1]; j++) {
                if (Cols[j] != (i + startRow))
                    sum += Values[j] * vecX[Cols[j]];
                else
                    diagElem = Values[j];
            }
            diff = vecX[i + startRow];
            vecX[i + startRow] = (vecB[i + startRow] - sum) / diagElem;

            if (fabs(diff - vecX[i + startRow]) < accur) {
                conv++;
            }
        }

        if (conv == (endRow - startRow)) {
            --countThreads;
            cv.notify_all();
          //  printf("\nПонадобилось итераций для решения с точностью %g: %d\n", accur, k );
            break;
        } else if (k == iter - 1) {
            printf("\nРешение не найдено.\n");
            break;
        }
    }
}


void printVectorX(vector<double>& vec) {
    for (int i = 0; i < N ; i++) {
        printf("%.9f\n", vec[i]);
    }
}
void printArray(vector<vector<double>>& A){
    for (int i = 0; i < N ; i++) {
        for (int j = 0; j < N; j++)
            printf("%.6f\t", A[i][j]);
        printf("\n");
    }
}
void conv2CSR(vector<vector<double>>& arr, vector<double>& Values, vector<int>& Cols,
              vector<int>& RowPtr, int startRow, int endRow) {
    int k = 0;
    RowPtr[k] = k;
    int y = 0;
    for (int i = startRow; i < endRow; i++) {
        for (int j = 0; j < N; j++) {
            if (arr[i][j] != 0) {
                Values.push_back(arr[i][j]);
                Cols.push_back(j);
                k++;
            }
        }
        RowPtr[y + 1] = k;
        y++;
    }
}

void rez2(vector<vector<double>>& A, vector<double>& b, vector<double>& x){
    vector<double> residual(b.size(), 0);
    for (int i = 0; i < N; i++){
    double sum = 0;
        for (int j = 0; j < N; j++)
            sum+= A[i][j] * x[j];
        residual[i] = b[i] - sum;
    }
        b = residual;
}
