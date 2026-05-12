/*
 * ============================================================
 *   PARCEL DELIVERY OPTIMIZER
 *   Algorithms Course Project — C++11
 *
 *   Algorithms implemented:
 *     - Merge Sort          (sort by distance)
 *     - Greedy / EDF        (earliest-deadline-first scheduling)
 *     - 0/1 Knapsack DP     (weight-capacity optimization)
 *     - Priority Queue      (urgency-based dispatch)
 *
 *   Author : Asliraf Samaylan
 *   Course : Algorithms / DSA Lab, IIUC
 * ============================================================
 */

#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <vector>
#include <queue>
#include <string>
#include <algorithm>
#include <limits>
#include <cctype>
#include <ctime>
using namespace std;

// ============================================================
//  CROSS-PLATFORM SCREEN CLEAR
// ============================================================
void clearScreen() {
    cout << "\033[2J\033[1;1H";
}

// ============================================================
//  DATA STRUCTURES
// ============================================================
struct Parcel {
    int    id            = 0;
    string sender;
    string receiver;
    string status        = "Booked";
    int    deliveryTime  = 0;   // deadline hour (e.g. 14 = 2 pm)
    int    distance      = 0;   // km
    int    weight        = 0;   // kg
    string location      = "Warehouse";
    string statusHistory;       // timestamped log of status changes
    bool   assigned      = false;
    int    assignedStaffId = -1;
};

struct Staff {
    int    id           = 0;
    string name;
    string joiningDate;
    int    totalAssigned = 0;
};

// Priority-queue comparator: lower urgency score = higher priority
// Urgency score = deliveryTime * 2 + distance (tune as needed)
struct ParcelUrgency {
    bool operator()(const Parcel* a, const Parcel* b) const {
        int scoreA = a->deliveryTime * 2 + a->distance;
        int scoreB = b->deliveryTime * 2 + b->distance;
        return scoreA > scoreB; // min-heap on urgency
    }
};

// ============================================================
//  GLOBAL STATE
// ============================================================
vector<Parcel> parcels;
vector<Staff>  staffList;
int nextParcelId = 1;

// ============================================================
//  UTILITY HELPERS
// ============================================================
static const int CONSOLE_WIDTH = 72;

void printLine(char ch = '-') {
    cout << string(CONSOLE_WIDTH, ch) << "\n";
}

void centerText(const string& text) {
    int pad = (CONSOLE_WIDTH - (int)text.size()) / 2;
    if (pad > 0) cout << string(pad, ' ');
    cout << text << "\n";
}

void centerList(const vector<string>& items) {
    for (const string& item : items) centerText(item);
}

string repeat(char ch, int count) {
    return string(max(count, 0), ch);
}

string centerAlign(const string& text, int width = CONSOLE_WIDTH) {
    int pad = (width - (int)text.size()) / 2;
    if (pad > 0) return string(pad, ' ') + text;
    return text;
}

string trim(const string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    size_t end   = s.find_last_not_of(" \t\r\n");
    return (start == string::npos) ? "" : s.substr(start, end - start + 1);
}

// Safe integer input with prompt
int readInt(const string& prompt) {
    int val;
    while (true) {
        centerText(prompt);
        cin >> val;
        if (!cin.fail()) {
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            return val;
        }
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        centerText("[!] Invalid input — please enter a number.");
    }
}

// Current timestamp string HH:MM
string currentTimestamp() {
    time_t now = time(nullptr);
    tm*    t   = localtime(&now);
    char   buf[8];
    strftime(buf, sizeof(buf), "%H:%M", t);
    return string(buf);
}

// ============================================================
//  FILE PERSISTENCE — STAFF
// ============================================================
void saveStaffData() {
    ofstream fout("staff.txt");
    if (!fout.is_open()) { cerr << "[!] Cannot write staff.txt\n"; return; }

    const int wID = 4, wName = 18, wDate = 14, wTotal = 14;
    string sep = "+" + repeat('-', wID+2) + "+" + repeat('-', wName+2) + "+"
               + repeat('-', wDate+2) + "+" + repeat('-', wTotal+2) + "+";

    fout << centerAlign("Parcel Delivery Optimizer — Staff Records") << "\n\n";
    fout << sep << "\n";
    fout << "| " << setw(wID)    << left << "ID"
         << " | " << setw(wName)  << left << "NAME"
         << " | " << setw(wDate)  << left << "JOINED"
         << " | " << setw(wTotal) << left << "ASSIGNED" << " |\n";
    fout << sep << "\n";
    for (const Staff& s : staffList) {
        fout << "| " << setw(wID)    << left << s.id
             << " | " << setw(wName)  << left << s.name
             << " | " << setw(wDate)  << left << s.joiningDate
             << " | " << setw(wTotal) << left << s.totalAssigned << " |\n";
    }
    fout << sep << "\n";
    fout.close();
}

void loadStaffData() {
    ifstream fin("staff.txt");
    if (!fin.is_open()) return;

    staffList.clear();
    string line;
    // skip 2 header lines + blank + separator + header row + separator = 6 lines
    for (int i = 0; i < 6; ++i) getline(fin, line);

    while (getline(fin, line)) {
        if (!line.empty() && line[0] == '+') break;

        vector<string> cols;
        size_t start = 0, end;
        while ((end = line.find('|', start)) != string::npos) {
            string col = trim(line.substr(start, end - start));
            if (!col.empty()) cols.push_back(col);
            start = end + 1;
        }
        if (start < line.size()) {
            string col = trim(line.substr(start));
            if (!col.empty()) cols.push_back(col);
        }

        if (cols.size() != 4) continue;
        try {
            Staff s;
            s.id           = stoi(cols[0]);
            s.name         = cols[1];
            s.joiningDate  = cols[2];
            s.totalAssigned = stoi(cols[3]);
            staffList.push_back(s);
        } catch (...) { continue; }
    }
    fin.close();
}

// ============================================================
//  FILE PERSISTENCE — PARCELS
// ============================================================
void saveParcelData() {
    ofstream fout("parcels.txt");
    if (!fout.is_open()) { cerr << "[!] Cannot write parcels.txt\n"; return; }

    // Save nextParcelId on first line as metadata
    fout << "NEXT_ID=" << nextParcelId << "\n";
    fout << centerAlign("Parcel Delivery Optimizer — Parcel Records") << "\n\n";

    const int wID=3, wSend=12, wRecv=12, wStat=12, wTime=6,
              wDist=6, wWt=6, wLoc=12, wAsgn=6, wSID=6, wHist=24;

    string sep = "+" + repeat('-',wID+2) + "+" + repeat('-',wSend+2) + "+"
               + repeat('-',wRecv+2) + "+" + repeat('-',wStat+2) + "+"
               + repeat('-',wTime+2) + "+" + repeat('-',wDist+2) + "+"
               + repeat('-',wWt+2)   + "+" + repeat('-',wLoc+2)  + "+"
               + repeat('-',wAsgn+2) + "+" + repeat('-',wSID+2)  + "+"
               + repeat('-',wHist+2) + "+";

    fout << sep << "\n";
    fout << "| " << setw(wID)   << left << "ID"
         << " | " << setw(wSend) << left << "SENDER"
         << " | " << setw(wRecv) << left << "RECEIVER"
         << " | " << setw(wStat) << left << "STATUS"
         << " | " << setw(wTime) << left << "TIME"
         << " | " << setw(wDist) << left << "DIST"
         << " | " << setw(wWt)   << left << "WT"
         << " | " << setw(wLoc)  << left << "LOCATION"
         << " | " << setw(wAsgn) << left << "ASGN"
         << " | " << setw(wSID)  << left << "SID"
         << " | " << setw(wHist) << left << "HISTORY" << " |\n";
    fout << sep << "\n";

    for (const Parcel& p : parcels) {
        // Replace any pipe characters in history with semicolons for safe parsing
        string safeHistory = p.statusHistory;
        replace(safeHistory.begin(), safeHistory.end(), '|', ';');

        fout << "| " << setw(wID)   << left << p.id
             << " | " << setw(wSend) << left << p.sender
             << " | " << setw(wRecv) << left << p.receiver
             << " | " << setw(wStat) << left << p.status
             << " | " << setw(wTime) << left << p.deliveryTime
             << " | " << setw(wDist) << left << p.distance
             << " | " << setw(wWt)   << left << p.weight
             << " | " << setw(wLoc)  << left << p.location
             << " | " << setw(wAsgn) << left << (p.assigned ? "Yes" : "No")
             << " | " << setw(wSID)  << left << p.assignedStaffId
             << " | " << setw(wHist) << left << safeHistory << " |\n";
    }
    fout << sep << "\n";
    fout.close();
}

void loadParcelData() {
    ifstream fin("parcels.txt");
    if (!fin.is_open()) return;

    parcels.clear();
    string line;

    // First line: NEXT_ID metadata
    if (getline(fin, line)) {
        if (line.rfind("NEXT_ID=", 0) == 0) {
            try { nextParcelId = stoi(line.substr(8)); } catch (...) {}
        }
    }

    // skip header lines (2 text + blank + separator + header row + separator = 6)
    for (int i = 0; i < 6; ++i) getline(fin, line);

    while (getline(fin, line)) {
        if (!line.empty() && line[0] == '+') break;

        vector<string> cols;
        size_t start = 0, end;
        while ((end = line.find('|', start)) != string::npos) {
            string col = trim(line.substr(start, end - start));
            if (!col.empty()) cols.push_back(col);
            start = end + 1;
        }
        if (start < line.size()) {
            string col = trim(line.substr(start));
            if (!col.empty()) cols.push_back(col);
        }

        if (cols.size() != 11) continue;
        try {
            Parcel p;
            p.id             = stoi(cols[0]);
            p.sender         = cols[1];
            p.receiver       = cols[2];
            p.status         = cols[3];
            p.deliveryTime   = stoi(cols[4]);
            p.distance       = stoi(cols[5]);
            p.weight         = stoi(cols[6]);
            p.location       = cols[7];
            p.assigned       = (cols[8] == "Yes");
            p.assignedStaffId = stoi(cols[9]);
            p.statusHistory  = cols[10];
            parcels.push_back(p);
        } catch (...) { continue; }
    }
    fin.close();
}

// ============================================================
//  ALGORITHMS
// ============================================================

// --- Merge Sort by distance ---
void mergeParcels(vector<Parcel>& arr, int l, int m, int r) {
    vector<Parcel> left(arr.begin() + l, arr.begin() + m + 1);
    vector<Parcel> right(arr.begin() + m + 1, arr.begin() + r + 1);
    int i = 0, j = 0, k = l;
    while (i < (int)left.size() && j < (int)right.size()) {
        arr[k++] = (left[i].distance <= right[j].distance) ? left[i++] : right[j++];
    }
    while (i < (int)left.size())  arr[k++] = left[i++];
    while (j < (int)right.size()) arr[k++] = right[j++];
}

void mergeSort(vector<Parcel>& arr, int l, int r) {
    if (l < r) {
        int m = (l + r) / 2;
        mergeSort(arr, l, m);
        mergeSort(arr, m + 1, r);
        mergeParcels(arr, l, m, r);
    }
}

// --- Greedy: display parcels sorted by earliest deadline ---
void greedyDeliveryOrder() {
    if (parcels.empty()) { centerText("No parcels to display."); return; }
    vector<Parcel> temp = parcels;
    sort(temp.begin(), temp.end(), [](const Parcel& a, const Parcel& b) {
        return a.deliveryTime < b.deliveryTime;
    });
    printLine();
    centerText("GREEDY — EARLIEST DEADLINE FIRST ORDER");
    printLine();
    for (const Parcel& p : temp) {
        centerText("Parcel #" + to_string(p.id)
            + "  To: " + p.receiver
            + "  Deadline: " + to_string(p.deliveryTime) + "h"
            + "  Dist: " + to_string(p.distance) + "km");
    }
}

// --- Greedy: auto-assign unassigned parcels to staff (EDF + round-robin) ---
void greedyAssignParcels() {
    vector<Parcel*> unassigned;
    for (Parcel& p : parcels)
        if (!p.assigned) unassigned.push_back(&p);

    if (staffList.empty() || unassigned.empty()) {
        centerText("[!] No staff or unassigned parcels available.");
        return;
    }

    sort(unassigned.begin(), unassigned.end(), [](Parcel* a, Parcel* b) {
        return a->deliveryTime < b->deliveryTime;
    });

    int idx = 0;
    for (Parcel* p : unassigned) {
        p->assigned       = true;
        p->assignedStaffId = staffList[idx].id;
        staffList[idx].totalAssigned++;
        idx = (idx + 1) % (int)staffList.size();
    }

    centerText("[OK] Greedy assignment complete — "
        + to_string((int)unassigned.size()) + " parcel(s) assigned.");
    saveStaffData();
    saveParcelData();
}

// --- 0/1 Knapsack DP: max weight deliverable within capacity ---
void dpKnapsack(int capacity) {
    int n = (int)parcels.size();
    if (n == 0) { centerText("No parcels available."); return; }

    vector<vector<int>> dp(n + 1, vector<int>(capacity + 1, 0));
    for (int i = 1; i <= n; i++) {
        int w = parcels[i-1].weight;
        for (int c = 0; c <= capacity; c++) {
            dp[i][c] = dp[i-1][c];
            if (w <= c)
                dp[i][c] = max(dp[i][c], w + dp[i-1][c-w]);
        }
    }

    // Traceback — find which parcels are selected
    vector<int> selected;
    int c = capacity;
    for (int i = n; i >= 1; i--) {
        if (dp[i][c] != dp[i-1][c]) {
            selected.push_back(parcels[i-1].id);
            c -= parcels[i-1].weight;
        }
    }

    printLine();
    centerText("0/1 KNAPSACK — MAX WEIGHT IN " + to_string(capacity) + "kg CAPACITY");
    printLine();
    centerText("Optimal total weight: " + to_string(dp[n][capacity]) + " kg");
    centerText("Selected parcel IDs: ");
    string ids;
    for (int id : selected) ids += "#" + to_string(id) + "  ";
    if (!ids.empty()) centerText(ids);
}

// --- Priority Queue: urgency-based dispatch ---
void priorityDispatch() {
    priority_queue<Parcel*, vector<Parcel*>, ParcelUrgency> pq;

    for (Parcel& p : parcels)
        if (!p.assigned && p.status != "Delivered")
            pq.push(&p);

    if (pq.empty()) {
        centerText("No unassigned parcels in dispatch queue.");
        return;
    }

    printLine();
    centerText("PRIORITY DISPATCH QUEUE (by urgency score)");
    centerText("Urgency = DeliveryTime x 2 + Distance  [lower = higher priority]");
    printLine();

    int rank = 1;
    while (!pq.empty()) {
        Parcel* p = pq.top(); pq.pop();
        int score = p->deliveryTime * 2 + p->distance;
        centerText("Rank " + to_string(rank++) + "  |  Parcel #" + to_string(p->id)
            + "  To: " + p->receiver
            + "  Score: " + to_string(score)
            + "  Deadline: " + to_string(p->deliveryTime) + "h");
    }
}

// ============================================================
//  ANALYTICS REPORT
// ============================================================
void analyticsReport() {
    if (parcels.empty()) { centerText("No data to analyze."); return; }

    int total       = (int)parcels.size();
    int delivered   = 0;
    int inTransit   = 0;
    int booked      = 0;
    int assigned    = 0;
    int totalDist   = 0;
    int totalWeight = 0;
    int maxWeight   = 0;
    int heaviestId  = -1;

    for (const Parcel& p : parcels) {
        if (p.status == "Delivered")   delivered++;
        else if (p.status == "Picked") inTransit++;
        else                           booked++;
        if (p.assigned) assigned++;
        totalDist   += p.distance;
        totalWeight += p.weight;
        if (p.weight > maxWeight) {
            maxWeight  = p.weight;
            heaviestId = p.id;
        }
    }

    // Busiest staff
    string busiestName = "N/A";
    int    busiestLoad = 0;
    for (const Staff& s : staffList) {
        if (s.totalAssigned > busiestLoad) {
            busiestLoad = s.totalAssigned;
            busiestName = s.name;
        }
    }

    float deliveryRate = total > 0 ? (delivered * 100.0f / total) : 0;
    float avgDist      = total > 0 ? (totalDist * 1.0f / total)   : 0;

    printLine('=');
    centerText("DELIVERY ANALYTICS REPORT");
    printLine('=');
    centerText("Total Parcels     : " + to_string(total));
    centerText("Delivered         : " + to_string(delivered)
        + "  (" + to_string((int)deliveryRate) + "%)");
    centerText("In Transit        : " + to_string(inTransit));
    centerText("Booked / Pending  : " + to_string(booked));
    centerText("Assigned to Staff : " + to_string(assigned));
    printLine();
    centerText("Avg Distance      : " + to_string((int)avgDist) + " km");
    centerText("Total Weight      : " + to_string(totalWeight) + " kg");
    if (heaviestId != -1)
        centerText("Heaviest Parcel   : #" + to_string(heaviestId)
            + "  (" + to_string(maxWeight) + " kg)");
    printLine();
    centerText("Staff Count       : " + to_string((int)staffList.size()));
    centerText("Busiest Staff     : " + busiestName
        + "  (" + to_string(busiestLoad) + " parcels)");
    printLine('=');
}

// ============================================================
//  SEARCH
// ============================================================
void searchParcels() {
    clearScreen();
    printLine();
    centerText("SEARCH PARCELS");
    printLine();
    centerList({"[1] Search by Sender",
                "[2] Search by Receiver",
                "[3] Search by Status"});
    int opt = readInt("Enter choice:");

    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    centerText("Enter search term:");
    string term;
    getline(cin, term);
    string termLower = term;
    transform(termLower.begin(), termLower.end(), termLower.begin(), ::tolower);

    bool found = false;
    for (const Parcel& p : parcels) {
        string field;
        if      (opt == 1) field = p.sender;
        else if (opt == 2) field = p.receiver;
        else               field = p.status;

        string fieldLower = field;
        transform(fieldLower.begin(), fieldLower.end(), fieldLower.begin(), ::tolower);

        if (fieldLower.find(termLower) != string::npos) {
            centerText("Parcel #" + to_string(p.id)
                + "  " + p.sender + " -> " + p.receiver
                + "  Status: " + p.status
                + "  Dist: " + to_string(p.distance) + "km"
                + "  Weight: " + to_string(p.weight) + "kg");
            found = true;
        }
    }
    if (!found) centerText("No parcels matched '" + term + "'.");
}

// ============================================================
//  VIEW HELPERS
// ============================================================
void viewParcels() {
    if (parcels.empty()) { centerText("No parcels on record."); return; }
    printLine();
    centerText("ALL PARCELS");
    printLine();
    for (const Parcel& p : parcels) {
        string info = "#" + to_string(p.id)
            + "  " + p.sender + " -> " + p.receiver
            + "  [" + p.status + "]"
            + "  " + to_string(p.distance) + "km"
            + "  " + to_string(p.weight) + "kg"
            + "  @ " + p.location;
        if (p.assigned) {
            for (const Staff& s : staffList)
                if (s.id == p.assignedStaffId)
                    info += "  Staff: " + s.name;
        } else {
            info += "  [Unassigned]";
        }
        centerText(info);
    }
}

void viewStaffDetails() {
    if (staffList.empty()) { centerText("No staff on record."); return; }
    printLine();
    centerText("STAFF DETAILS");
    printLine();
    for (const Staff& s : staffList) {
        centerText("ID: " + to_string(s.id)
            + "  " + s.name
            + "  Joined: " + s.joiningDate
            + "  Parcels: " + to_string(s.totalAssigned));
        for (const Parcel& p : parcels) {
            if (p.assigned && p.assignedStaffId == s.id) {
                centerText("  -> Parcel #" + to_string(p.id)
                    + "  To: " + p.receiver
                    + "  [" + p.status + "]"
                    + "  Deadline: " + to_string(p.deliveryTime) + "h");
            }
        }
    }
}

// ============================================================
//  ADMIN OPERATIONS
// ============================================================
void addNewParcel() {
    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    string sender, receiver;
    centerText("Enter Sender Name:"); getline(cin, sender);
    centerText("Enter Receiver Name:"); getline(cin, receiver);
    int time = readInt("Enter Delivery Deadline (hour, e.g. 14 for 2pm):");
    int dist = readInt("Enter Distance (km):");
    int wt   = readInt("Enter Weight (kg):");

    Parcel p;
    p.id           = nextParcelId++;
    p.sender       = sender;
    p.receiver     = receiver;
    p.status       = "Booked";
    p.deliveryTime = time;
    p.distance     = dist;
    p.weight       = wt;
    p.location     = "Warehouse";
    p.statusHistory = "[" + currentTimestamp() + "] Booked";

    parcels.push_back(p);
    centerText("[OK] Parcel #" + to_string(p.id) + " added successfully.");
    saveParcelData();
}

void addNewStaff() {
    int id = readInt("Enter New Staff ID:");

    // Duplicate check
    for (const Staff& s : staffList) {
        if (s.id == id) {
            centerText("[!] Staff ID " + to_string(id) + " already exists.");
            return;
        }
    }

    cin.ignore(numeric_limits<streamsize>::max(), '\n');

    string name, joinDate;

    centerText("Enter Staff Name:");
    getline(cin, name);

    centerText("Enter Joining Date (YYYY-MM-DD):");
    getline(cin, joinDate);

    Staff newStaff;
    newStaff.id = id;
    newStaff.name = name;
    newStaff.joiningDate = joinDate;
    newStaff.totalAssigned = 0;

    staffList.push_back(newStaff);

    centerText("[OK] Staff added: " + name);

    saveStaffData();
}
void assignStaff() {
    viewParcels();
    int parcelId = readInt("Enter Parcel ID to assign:");
    if (staffList.empty()) { centerText("[!] No staff available."); return; }

    viewStaffDetails();
    int staffId = readInt("Enter Staff ID to assign:");

    for (Parcel& p : parcels) {
        if (p.id == parcelId) {
            if (p.assigned) {
                // Decrement previous staff count
                for (Staff& s : staffList)
                    if (s.id == p.assignedStaffId && s.totalAssigned > 0)
                        s.totalAssigned--;
            }
            p.assigned        = true;
            p.assignedStaffId = staffId;
            for (Staff& s : staffList)
                if (s.id == staffId) s.totalAssigned++;

            centerText("[OK] Parcel #" + to_string(parcelId)
                + " assigned to Staff ID " + to_string(staffId) + ".");
            saveStaffData();
            saveParcelData();
            return;
        }
    }
    centerText("[!] Parcel ID not found.");
}

void deleteParcel() {
    viewParcels();
    int id = readInt("Enter Parcel ID to delete:");
    for (int i = 0; i < (int)parcels.size(); i++) {
        if (parcels[i].id == id) {
            // If assigned, decrement staff count
            if (parcels[i].assigned) {
                for (Staff& s : staffList)
                    if (s.id == parcels[i].assignedStaffId && s.totalAssigned > 0)
                        s.totalAssigned--;
            }
            parcels.erase(parcels.begin() + i);
            centerText("[OK] Parcel #" + to_string(id) + " deleted.");
            saveStaffData();
            saveParcelData();
            return;
        }
    }
    centerText("[!] Parcel ID not found.");
}

// ============================================================
//  STAFF OPERATIONS
// ============================================================
void updateStatus(int staffId) {
    viewParcels();
    int parcelId = readInt("Enter Parcel ID to update:");

    for (Parcel& p : parcels) {
        if (p.id == parcelId && p.assigned && p.assignedStaffId == staffId) {
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            centerText("Enter new status (Picked / In Transit / Delivered):");
            string newStatus; getline(cin, newStatus);
            centerText("Enter current location:");
            string newLoc; getline(cin, newLoc);

            p.status   = newStatus;
            p.location = newLoc;

            // Append timestamped entry to history
            string entry = "[" + currentTimestamp() + "] " + newStatus + " @ " + newLoc;
            if (!p.statusHistory.empty()) p.statusHistory += " | ";
            p.statusHistory += entry;

            centerText("[OK] Status updated: " + entry);
            saveParcelData();
            return;
        }
    }
    centerText("[!] Parcel not found or not assigned to you.");
}

void viewMyParcels(int staffId) {
    bool found = false;
    printLine();
    centerText("MY ASSIGNED PARCELS");
    printLine();
    for (const Parcel& p : parcels) {
        if (p.assigned && p.assignedStaffId == staffId) {
            centerText("Parcel #" + to_string(p.id)
                + "  To: " + p.receiver
                + "  [" + p.status + "]"
                + "  Deadline: " + to_string(p.deliveryTime) + "h"
                + "  @ " + p.location);
            if (!p.statusHistory.empty())
                centerText("  History: " + p.statusHistory);
            found = true;
        }
    }
    if (!found) centerText("No parcels assigned to you.");
}

// ============================================================
//  USER OPERATIONS
// ============================================================
void userTrack() {
    int id = readInt("Enter Parcel ID to track:");
    for (const Parcel& p : parcels) {
        if (p.id == id) {
            printLine();
            centerText("PARCEL #" + to_string(id) + " TRACKING");
            printLine();
            centerText("Status   : " + p.status);
            centerText("Location : " + p.location);
            centerText("Receiver : " + p.receiver);
            if (!p.statusHistory.empty())
                centerText("History  : " + p.statusHistory);
            return;
        }
    }
    centerText("[!] Parcel not found.");
}

void userCancel() {
    int id = readInt("Enter Parcel ID to cancel:");
    for (int i = 0; i < (int)parcels.size(); i++) {
        if (parcels[i].id == id) {
            if (parcels[i].status != "Booked") {
                centerText("[!] Cannot cancel — parcel is already " + parcels[i].status + ".");
                return;
            }
            parcels.erase(parcels.begin() + i);
            centerText("[OK] Parcel #" + to_string(id) + " cancelled.");
            saveParcelData();
            return;
        }
    }
    centerText("[!] Parcel not found.");
}

// ============================================================
//  ROLE MENUS
// ============================================================
void adminMenu() {
    int choice;
    do {
        clearScreen();
        printLine('=');
        centerText("ADMIN PANEL");
        printLine('=');
        centerList({
            "[1]  View All Parcels",
            "[2]  Assign Staff to Parcel",
            "[3]  Sort Parcels by Distance (Merge Sort)",
            "[4]  Show EDF Delivery Order (Greedy)",
            "[5]  Auto-Assign by Deadline (Greedy EDF)",
            "[6]  Knapsack Optimizer (DP)",
            "[7]  Priority Dispatch Queue",
            "[8]  Analytics Report",
            "[9]  Search Parcels",
            "[10] Add New Parcel",
            "[11] Add New Staff",
            "[12] View Staff Details",
            "[13] Delete Parcel",
            "[0]  Logout"
        });
        printLine();
        choice = readInt("Enter choice:");

        clearScreen();
        switch (choice) {
            case 1:  viewParcels(); break;
            case 2:  assignStaff(); break;
            case 3:
                if (!parcels.empty()) {
                    mergeSort(parcels, 0, (int)parcels.size()-1);
                    saveParcelData();
                    centerText("[OK] Parcels sorted by distance.");
                    viewParcels();
                } break;
            case 4:  greedyDeliveryOrder(); break;
            case 5:  greedyAssignParcels(); break;
            case 6:  dpKnapsack(readInt("Enter vehicle capacity (kg):")); break;
            case 7:  priorityDispatch(); break;
            case 8:  analyticsReport(); break;
            case 9:  searchParcels(); break;
            case 10: addNewParcel(); break;
            case 11: addNewStaff(); break;
            case 12: viewStaffDetails(); break;
            case 13: deleteParcel(); break;
            case 0:  break;
            default: centerText("[!] Invalid choice.");
        }
        if (choice != 0) {
            centerText("\nPress Enter to continue...");
            cin.get();
        }
    } while (choice != 0);
}

void staffMenu() {
    int staffId = readInt("Enter your Staff ID:");
    bool valid = false;
    for (const Staff& s : staffList)
        if (s.id == staffId) { valid = true; break; }
    if (!valid) { centerText("[!] Staff ID not found."); return; }

    int choice;
    do {
        clearScreen();
        printLine('=');
        centerText("STAFF PANEL");
        printLine('=');
        centerList({
            "[1] View My Parcels",
            "[2] Update Parcel Status",
            "[0] Logout"
        });
        printLine();
        choice = readInt("Enter choice:");
        clearScreen();
        switch (choice) {
            case 1: viewMyParcels(staffId); break;
            case 2: updateStatus(staffId); break;
            case 0: break;
            default: centerText("[!] Invalid choice.");
        }
        if (choice != 0) {
            centerText("\nPress Enter to continue...");
            cin.get();
        }
    } while (choice != 0);
}

void userMenu() {
    int choice;
    do {
        clearScreen();
        printLine('=');
        centerText("USER PANEL");
        printLine('=');
        centerList({
            "[1] Track Parcel",
            "[2] Cancel Parcel",
            "[0] Exit"
        });
        printLine();
        choice = readInt("Enter choice:");
        clearScreen();
        switch (choice) {
            case 1: userTrack(); break;
            case 2: userCancel(); break;
            case 0: break;
            default: centerText("[!] Invalid choice.");
        }
        if (choice != 0) {
            centerText("\nPress Enter to continue...");
            cin.get();
        }
    } while (choice != 0);
}

// ============================================================
//  MAIN
// ============================================================
int main() {
    loadStaffData();
    loadParcelData();

    int role;
    do {
        clearScreen();
        printLine('=');
        centerText("PARCEL DELIVERY OPTIMIZER");
        centerText("Algorithms Course Project — IIUC");
        printLine('=');
        centerList({
            "[1] Admin Login",
            "[2] Delivery Staff Login",
            "[3] User / Customer Access",
            "[0] Exit"
        });
        printLine();
        role = readInt("Select role:");

        clearScreen();
        switch (role) {
            case 1: adminMenu(); break;
            case 2: staffMenu(); break;
            case 3: userMenu(); break;
            case 0:
                saveStaffData();
                saveParcelData();
                centerText("Data saved. Goodbye!");
                break;
            default: centerText("[!] Invalid option.");
        }
    } while (role != 0);

    return 0;
}
