#include "pch.h"
#include "AccountInfo.h"
#include "Transaction.h"
#include "TransactionImporter.h"
#include "Utils.h"
#include <vector>
#include <thread>

TransactionImporter g_transactionImporter;

void deleteAllAccounts()
{
	std::vector<AccountBase*> accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	for (size_t i = 0; i < accounts.size(); i++) {
		delete accounts[i];
	}

	accounts = AccountBase::getAllAccountsOfType(AccountBase::ENVELOPE);
	for (size_t i = 0; i < accounts.size(); i++) {
		delete accounts[i];
	}

	accounts = AccountBase::getAllAccountsOfType(AccountBase::GROUP);
	for (size_t i = 0; i < accounts.size(); i++) {
		delete accounts[i];
	}

	AccountBase::calcNextAccountId();
}

void doCreateAccounts()
{
	// Test create
	Account* pAccount1 = new Account;
	pAccount1->setName(L"acct1");
	pAccount1->addBalance(100);

	Account* pAccount2 = new Account;
	pAccount2->setName(L"acct2");
	pAccount2->addBalance(200);

	Account* pAccount3 = new Account;
	pAccount3->setName(L"acct3");
	pAccount3->addBalance(300);
}

int doSerializeAccounts()
{
	std::vector<AccountBase*> accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	return serialize(accounts, "test.xml");
}

TEST(TestAccounts, TestCreateAccount) {
	doCreateAccounts();

	std::vector<AccountBase*> accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	EXPECT_EQ(3, accounts.size());

	Account* pAccount1 = dynamic_cast<Account*>(AccountBase::lookupById(0));
	Account* pAccount2 = dynamic_cast<Account*>(AccountBase::lookupById(1));
	Account* pAccount3 = dynamic_cast<Account*>(AccountBase::lookupById(2));

	EXPECT_TRUE(pAccount1);
	EXPECT_TRUE(pAccount2);
	EXPECT_TRUE(pAccount3);

	deleteAllAccounts();

	accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	EXPECT_TRUE(accounts.empty());
}

TEST(TestAccounts, TestSerializeAccount) {

	deleteAllAccounts();
	std::vector<AccountBase*> accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	EXPECT_TRUE(accounts.empty());

	// Set up accounts
	doCreateAccounts();

	accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	EXPECT_EQ(3, accounts.size());

	// Test serialize
	EXPECT_EQ(ERROR_SUCCESS, doSerializeAccounts());

	deleteAllAccounts();
}

TEST(TestAccounts, TestDeserializeAccounts) {
	// Test deserialize
	deleteAllAccounts();
	std::vector<AccountBase*> accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	EXPECT_TRUE(accounts.empty());

	std::vector<unsigned int> accountIds;
	doCreateAccounts();
	accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);

	for (size_t i = 0; i < accounts.size(); i++) {
		accountIds.push_back(accounts[i]->getId());
	}

	EXPECT_EQ(3, accountIds.size());

	EXPECT_EQ(ERROR_SUCCESS, doSerializeAccounts());
	deleteAllAccounts();

	accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	EXPECT_TRUE(accounts.empty());

	EXPECT_EQ(ERROR_SUCCESS, deserialize("test.xml", accounts));
	accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	EXPECT_EQ(3, accounts.size());

	Account* pAccount1 = dynamic_cast<Account*>(AccountBase::lookupById(accountIds[0]));
	Account* pAccount2 = dynamic_cast<Account*>(AccountBase::lookupById(accountIds[1]));
	Account* pAccount3 = dynamic_cast<Account*>(AccountBase::lookupById(accountIds[2]));

	EXPECT_EQ(accountIds[0], pAccount1->getId());
	EXPECT_EQ(accountIds[1], pAccount2->getId());
	EXPECT_EQ(accountIds[2], pAccount3->getId());

	EXPECT_EQ(std::wstring(L"acct1"), pAccount1->getName());
	EXPECT_EQ(std::wstring(L"acct2"), pAccount2->getName());
	EXPECT_EQ(std::wstring(L"acct3"), pAccount3->getName());

	EXPECT_EQ(100, pAccount1->getBalance());
	EXPECT_EQ(200, pAccount2->getBalance());
	EXPECT_EQ(300, pAccount3->getBalance());

	EXPECT_TRUE(pAccount1->getId() < 100);
	EXPECT_TRUE(pAccount2->getId() < 100);
	EXPECT_TRUE(pAccount3->getId() < 100);

	deleteAllAccounts();

	accounts = AccountBase::getAllAccountsOfType(AccountBase::ACCOUNT);
	EXPECT_TRUE(accounts.empty());
}

TEST(TestAccounts, TestDeposit) {
	deleteAllAccounts();
	Account* pAccount = new Account;
	Transaction* pTrans = Transaction::addTransaction(Transaction::DEPOSIT, 500, ACCOUNT_ID_INVALID, pAccount->getId(), ACCOUNT_ID_INVALID, nullptr, nullptr);

	EXPECT_EQ(0, pAccount->getBalance());

	pTrans->apply();
	EXPECT_EQ(500, pAccount->getBalance());
	pTrans->undo();
	EXPECT_EQ(0, pAccount->getBalance());
}

TEST(TestAccounts, TestTransfer) {
	deleteAllAccounts();
	Account* pAccount = new Account;
	Account* pAccountB = new Account;
	pAccount->addBalance(500);
	pAccountB->addBalance(100);

	Transaction* pTrans = Transaction::addTransaction(Transaction::TRANSFER, 400, pAccount->getId(), pAccountB->getId(), ACCOUNT_ID_INVALID, nullptr, nullptr);

	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(100, pAccountB->getBalance());

	pTrans->apply();
	EXPECT_EQ(100, pAccount->getBalance());
	EXPECT_EQ(500, pAccountB->getBalance());
	pTrans->undo();

	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(100, pAccountB->getBalance());
}

TEST(TestAccounts, TestExpense) {
	deleteAllAccounts();
	Account* pAccount = new Account;
	AccountGroup* pFolder = new AccountGroup;
	AccountEnvelope* pExpense = new AccountEnvelope;
	pExpense->addBalance(100);
	pFolder->addChild(pExpense);

	pAccount->addBalance(500);

	Transaction* pTrans = Transaction::addTransaction(Transaction::EXPENSE, -99, pAccount->getId(), ACCOUNT_ID_INVALID, pExpense->getId(), nullptr, nullptr);

	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(100, pExpense->getBalance());

	pTrans->apply();
	EXPECT_EQ(401, pAccount->getBalance());
	EXPECT_EQ(1, pExpense->getBalance());
	pTrans->undo();

	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(100, pExpense->getBalance());
}

TEST(TestAccounts, TestExpenseCC) {
	deleteAllAccounts();
	Account* pAccount = new Account;
	Account* pAccountCC = new Account;
	AccountGroup* pFolder = new AccountGroup;
	AccountEnvelope* pExpense = new AccountEnvelope;
	pExpense->addBalance(100);
	pFolder->addChild(pExpense);

	pAccount->addBalance(500);
	pAccountCC->setIsCCAccount(true);
	pAccountCC->setName(L"CC Account");

	Transaction* pTrans = Transaction::addTransaction(Transaction::EXPENSE, -99, pAccountCC->getId(), ACCOUNT_ID_INVALID, pExpense->getId(), nullptr, nullptr);

	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(0, pAccountCC->getBalance());
	EXPECT_EQ(100, pExpense->getBalance());

	pTrans->apply();
	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(-99, pAccountCC->getBalance());
	EXPECT_EQ(1, pExpense->getBalance());
	pTrans->undo();

	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(0, pAccountCC->getBalance());
	EXPECT_EQ(100, pExpense->getBalance());

	pTrans->apply();
	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(-99, pAccountCC->getBalance());
	EXPECT_EQ(1, pExpense->getBalance());

	// Now test paying the CC
	Transaction* pPayCCTrans = Transaction::addTransaction(Transaction::CCPAYMENT, -99, pAccount->getId(), pAccountCC->getId(), ACCOUNT_ID_PAY_CC, pAccount->getName(), L"Pay CC");
	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(-99, pAccountCC->getBalance());
	EXPECT_EQ(1, pExpense->getBalance());

	pPayCCTrans->apply();
	EXPECT_EQ(401, pAccount->getBalance());
	EXPECT_EQ(0, pAccountCC->getBalance());
	EXPECT_EQ(1, pExpense->getBalance());

	pPayCCTrans->undo();
	EXPECT_EQ(500, pAccount->getBalance());
	EXPECT_EQ(-99, pAccountCC->getBalance());
	EXPECT_EQ(1, pExpense->getBalance());

}

TEST(TestAccounts, TestIDManipulations) {
	deleteAllAccounts();

	AccountEnvelope* pCat = AccountEnvelope::getOrCreateCCEnvelope();
	std::vector<AccountBase*> accounts = AccountBase::getAllAccountsOfType(AccountBase::ENVELOPE);

	EXPECT_EQ(1, accounts.size());
}

TEST(TestUtils, similarStrings)
{
	size_t similarity = Utils::looksSimilar(L"TST*Killa pie-prosper", L"Kill-A-Pie");
	EXPECT_EQ(3, similarity);

}

TEST(TestUtils, TestDateParse) {

	SYSTEMTIME sys= Utils::dateStringToSysTime(L"December 1 2022");
	EXPECT_EQ(2022, sys.wYear);
	EXPECT_EQ(1, sys.wDay);
	EXPECT_EQ(12, sys.wMonth);

	sys = Utils::dateStringToSysTime(L"5/6/23");
	EXPECT_EQ(2023, sys.wYear);
	EXPECT_EQ(6, sys.wDay);
	EXPECT_EQ(5, sys.wMonth);

	sys = Utils::dateStringToSysTime(L"6 7 2023");
	EXPECT_EQ(6, sys.wMonth);
	EXPECT_EQ(7, sys.wDay);
	EXPECT_EQ(2023, sys.wYear);

	sys = Utils::dateStringToSysTime(L"7 8 24");
	EXPECT_EQ(7, sys.wMonth);
	EXPECT_EQ(8, sys.wDay);
	EXPECT_EQ(2024, sys.wYear);

	sys = Utils::dateStringToSysTime(L"8-9-25");
	EXPECT_EQ(8, sys.wMonth);
	EXPECT_EQ(9, sys.wDay);
	EXPECT_EQ(2025, sys.wYear);

	sys = Utils::dateStringToSysTime(L"10 11 '25");
	EXPECT_EQ(10, sys.wMonth);
	EXPECT_EQ(11, sys.wDay);
	EXPECT_EQ(2025, sys.wYear);

}

TEST(TestUtils, TestDateCompare) {
	SYSTEMTIME a = { 0 }, b = { 0 };

	// Diff by one year
	a.wYear = 2023;
	a.wMonth = 1;
	a.wDay = 1;

	b.wYear = 2022;
	b.wMonth = 1;
	b.wDay = 1;

	EXPECT_EQ(1, Utils::compareDates(a, b));
	EXPECT_EQ(-1, Utils::compareDates(b, a));
	EXPECT_EQ(0, Utils::compareDates(a, a));
	EXPECT_EQ(0, Utils::compareDates(b, b));

	EXPECT_EQ(365, Utils::daysDiff(a, b));

	// Off by one day
	a.wYear = 2022;
	a.wDay = 2;

	EXPECT_EQ(1, Utils::compareDates(a, b));
	EXPECT_EQ(-1, Utils::compareDates(b, a));
	EXPECT_EQ(0, Utils::compareDates(a, a));
	EXPECT_EQ(0, Utils::compareDates(b, b));

	EXPECT_EQ(1, Utils::daysDiff(a, b));

	// Off by one hour
	a.wYear = 2022;
	a.wDay = 1;
	a.wHour = 1;

	EXPECT_EQ(1, Utils::compareDates(a, b));
	EXPECT_EQ(-1, Utils::compareDates(b, a));
	EXPECT_EQ(0, Utils::compareDates(a, a));
	EXPECT_EQ(0, Utils::compareDates(b, b));

	EXPECT_EQ(0, Utils::daysDiff(a, b));
}

TEST(TestReportig, TestDailySpend) {
	deleteAllAccounts();
	Account* pAccount = new Account;
	pAccount->addBalance(500 * 100);
	AccountEnvelope* pEnvelope = new AccountEnvelope();
	pEnvelope->setName(L"Dude");

	Transaction* pTrans = Transaction::addTransaction(Transaction::EXPENSE, 20000, pAccount->getId(), ACCOUNT_ID_INVALID, pEnvelope->getId(), L"Fred", nullptr, nullptr);
	pTrans->apply();

	int totalDays = 0, averageMonthly = 0;
	int dailySpend = pEnvelope->getAverageDailySpend(totalDays, averageMonthly);

	EXPECT_EQ(1, totalDays);
	EXPECT_EQ(dailySpend, 0);
	EXPECT_EQ(averageMonthly, 0);

	dailySpend = pEnvelope->getAverageDailySpend(totalDays, averageMonthly, false);
	EXPECT_EQ(1, totalDays);
	EXPECT_EQ(dailySpend, 20000);
	EXPECT_EQ(averageMonthly, 20000);


	SYSTEMTIME ts = { 0 };
	GetLocalTime(&ts);
	Utils::subtractDays(ts, 99);
	pEnvelope->setCreatedDate(ts);

	dailySpend = pEnvelope->getAverageDailySpend(totalDays, averageMonthly, false);
	EXPECT_EQ(100, totalDays);
	EXPECT_EQ(dailySpend, 200);
	EXPECT_EQ(averageMonthly, 5000);

	dailySpend = pEnvelope->getAverageDailySpend(totalDays, averageMonthly, false, -1, 1950);
	EXPECT_EQ(totalDays, 0);
	EXPECT_EQ(dailySpend, 0);
	EXPECT_EQ(averageMonthly, 0);

	GetLocalTime(&ts);
	dailySpend = pEnvelope->getAverageDailySpend(totalDays, averageMonthly, false, -1, ts.wYear);
	EXPECT_EQ(totalDays, 1);
	EXPECT_EQ(dailySpend, 20000);
	EXPECT_EQ(averageMonthly, 20000);

	dailySpend = pEnvelope->getAverageDailySpend(totalDays, averageMonthly, false, ts.wMonth, ts.wYear);
	EXPECT_EQ(totalDays, 1);
	EXPECT_EQ(dailySpend, 20000);
	EXPECT_EQ(averageMonthly, 20000);

	dailySpend = pEnvelope->getAverageDailySpend(totalDays, averageMonthly, false, ts.wMonth, ts.wYear-1);
	EXPECT_EQ(totalDays, 0);
	EXPECT_EQ(dailySpend, 0);
	EXPECT_EQ(averageMonthly, 0);

	ts.wMonth = (ts.wMonth == 12) ? 11 : ts.wMonth + 1;
	dailySpend = pEnvelope->getAverageDailySpend(totalDays, averageMonthly, false, ts.wMonth, ts.wYear);
	EXPECT_EQ(totalDays, 0);
	EXPECT_EQ(dailySpend, 0);
	EXPECT_EQ(averageMonthly, 0);
}


extern std::vector<Transaction*> _Transactions;

static void clearTransactionsAndMappings()
{
	for (Transaction* pTrans : _Transactions) {
		delete pTrans;
	}
	_Transactions.clear();

	std::vector<std::wstring> keys;
	for (const auto& entry : g_transactionImporter.map()) {
		keys.push_back(entry.first);
	}
	for (const auto& key : keys) {
		g_transactionImporter.deleteMapping(key.c_str());
	}
}

TEST(TestSerialization, TestXmlRoundTripFull) {
	deleteAllAccounts();
	clearTransactionsAndMappings();

	Account* pChecking = new Account;
	pChecking->setName(L"Checking");
	pChecking->addBalance(123456);
	pChecking->setContributesToBudget(true);
	pChecking->setHidden(false);
	SYSTEMTIME lastImport = { 0 };
	lastImport.wYear = 2026;
	lastImport.wMonth = 9;
	lastImport.wDay = 15;
	lastImport.wHour = 10;
	lastImport.wMinute = 30;
	lastImport.wSecond = 45;
	pChecking->setLastImportDate(lastImport);

	Account* pCard = new Account;
	pCard->setName(L"Visa");
	pCard->addBalance(-2500);
	pCard->setIsCCAccount(true);
	pCard->setContributesToBudget(false);
	pCard->setHidden(true);

	AccountGroup* pGroup = new AccountGroup;
	pGroup->setName(L"Monthly");
	pGroup->setExpenseLimit(50000);
	pGroup->setReadOnly(true);

	AccountEnvelope* pEnv = new AccountEnvelope;
	pEnv->setName(L"Groceries");
	pEnv->addBalance(40000);
	pEnv->setBudgeted(60000);
	pEnv->setSavingsGoal(100000);
	pEnv->setDefaultTransactionPayee(L"HEB");
	pEnv->setDefaultTransactionAmount(-12500);
	pEnv->setDefaultTransactionPayFromAccount(pChecking);
	pEnv->setDefaultTransactionPayToAccount(pCard);
	pEnv->setIsExpense(true);
	pEnv->setIsVirtualAccount(true);
	SYSTEMTIME created = { 0 };
	created.wYear = 2025;
	created.wMonth = 3;
	created.wDay = 1;
	created.wHour = 8;
	created.wMinute = 15;
	created.wSecond = 0;
	pEnv->setCreatedDate(created);
	pGroup->addChild(pEnv);

	AccountEnvelope* pCCEnv = AccountEnvelope::getOrCreateCCEnvelope();
	pCCEnv->setName(L"Pay CC");
	pCCEnv->addBalance(2500);
	pGroup->addChild(pCCEnv);

	// Place group BEFORE accounts to verify two-pass default account resolution
	std::vector<AccountBase*> topItems = { pGroup, pChecking, pCard };

	SYSTEMTIME tNewer = { 0 };
	tNewer.wYear = 2026;
	tNewer.wMonth = 10;
	tNewer.wDay = 20;
	tNewer.wHour = 14;
	tNewer.wMinute = 5;
	tNewer.wSecond = 9;
	Transaction::addTransaction(Transaction::EXPENSE, -4567, pChecking->getId(), ACCOUNT_ID_INVALID, pEnv->getId(), L"HEB", L"Weekly shop", &tNewer);

	SYSTEMTIME tOlder = { 0 };
	tOlder.wYear = 2026;
	tOlder.wMonth = 10;
	tOlder.wDay = 2;
	tOlder.wHour = 9;
	tOlder.wMinute = 0;
	tOlder.wSecond = 0;
	Transaction::addTransaction(Transaction::DEPOSIT, 200000, ACCOUNT_ID_INVALID, pChecking->getId(), ACCOUNT_ID_INVALID, L"Employer", L"Paycheck", &tOlder);

	g_transactionImporter.addMapping(L"HEB*", L"HEB", pEnv->getId());

	unsigned int checkingId = pChecking->getId();
	unsigned int cardId = pCard->getId();
	unsigned int groupId = pGroup->getId();
	unsigned int envId = pEnv->getId();

	const char* xmlFile = "test_full.xml";
	EXPECT_EQ(ERROR_SUCCESS, serialize(topItems, xmlFile));

	deleteAllAccounts();
	clearTransactionsAndMappings();

	std::vector<AccountBase*> loadedItems;
	EXPECT_EQ(ERROR_SUCCESS, deserialize(xmlFile, loadedItems));
	DeleteFileA(xmlFile);

	ASSERT_EQ(3u, loadedItems.size());

	Account* pLoadedChecking = dynamic_cast<Account*>(AccountBase::lookupById(checkingId));
	ASSERT_NE(nullptr, pLoadedChecking);
	EXPECT_EQ(std::wstring(L"Checking"), pLoadedChecking->getName());
	EXPECT_EQ(123456, pLoadedChecking->getBalance());
	EXPECT_TRUE(pLoadedChecking->getContributesToBudget());
	EXPECT_FALSE(pLoadedChecking->getHidden());
	EXPECT_EQ(0, Utils::compareDates(lastImport, pLoadedChecking->getLastImportDate()));
	EXPECT_EQ(10, pLoadedChecking->getLastImportDate().wHour);
	EXPECT_EQ(30, pLoadedChecking->getLastImportDate().wMinute);
	EXPECT_EQ(45, pLoadedChecking->getLastImportDate().wSecond);

	Account* pLoadedCard = dynamic_cast<Account*>(AccountBase::lookupById(cardId));
	ASSERT_NE(nullptr, pLoadedCard);
	EXPECT_TRUE(pLoadedCard->isCCAccount());
	EXPECT_FALSE(pLoadedCard->getContributesToBudget());
	EXPECT_TRUE(pLoadedCard->getHidden());

	AccountGroup* pLoadedGroup = dynamic_cast<AccountGroup*>(AccountBase::lookupById(groupId));
	ASSERT_NE(nullptr, pLoadedGroup);
	EXPECT_EQ(50000, pLoadedGroup->getExpenseLimit());
	EXPECT_TRUE(pLoadedGroup->getReadOnly());

	AccountEnvelope* pLoadedEnv = dynamic_cast<AccountEnvelope*>(AccountBase::lookupById(envId));
	ASSERT_NE(nullptr, pLoadedEnv);
	EXPECT_EQ(40000, pLoadedEnv->getBalance());
	EXPECT_EQ(60000, pLoadedEnv->getBudgeted());
	EXPECT_EQ(100000, pLoadedEnv->getSavingsGoal());
	EXPECT_EQ(std::wstring(L"HEB"), pLoadedEnv->getDefaultTransactionPayee());
	EXPECT_EQ(-12500, pLoadedEnv->getDefaultTransactionAmount());
	EXPECT_EQ(pLoadedChecking, pLoadedEnv->getDefaultTransactionPayFromAccount());
	EXPECT_EQ(pLoadedCard, pLoadedEnv->getDefaultTransactionPayToAccount());
	EXPECT_EQ(0, Utils::compareDates(created, pLoadedEnv->getCreatedDate()));

	AccountEnvelope* pLoadedCCEnv = dynamic_cast<AccountEnvelope*>(AccountBase::lookupById(ACCOUNT_ID_PAY_CC));
	ASSERT_NE(nullptr, pLoadedCCEnv);
	EXPECT_EQ(2500, pLoadedCCEnv->getBalance());

	auto txns = Transaction::getAllTransactions();
	ASSERT_EQ(2u, txns.size());
	// Sorted oldest-first
	EXPECT_EQ(Transaction::DEPOSIT, txns[0]->getType());
	EXPECT_EQ(200000, txns[0]->getAmount());
	EXPECT_EQ(Transaction::EXPENSE, txns[1]->getType());
	EXPECT_EQ(-4567, txns[1]->getAmount());
	EXPECT_EQ(14, txns[1]->getTimestamp().wHour);
	EXPECT_EQ(5, txns[1]->getTimestamp().wMinute);
	EXPECT_EQ(9, txns[1]->getTimestamp().wSecond);

	auto map = g_transactionImporter.map();
	ASSERT_EQ(1u, map.size());
	auto itr = map.find(L"HEB*");
	ASSERT_NE(map.end(), itr);
	EXPECT_EQ(std::wstring(L"HEB"), itr->second._payee);
	EXPECT_EQ(envId, itr->second._envelopeId);

	deleteAllAccounts();
	clearTransactionsAndMappings();
}

TEST(TestSerialization, TestSerializeRetriesOnSharingViolation) {
	deleteAllAccounts();
	clearTransactionsAndMappings();

	const char* xmlFile = "test_retry.xml";
	Account* pAcct = new Account;
	pAcct->setName(L"Checking");
	pAcct->addBalance(1000);
	std::vector<AccountBase*> items = { pAcct };

	ASSERT_EQ(ERROR_SUCCESS, serialize(items, xmlFile));

	// Simulate a cloud sync client holding the file open without FILE_SHARE_DELETE
	HANDLE hLock = CreateFileA(xmlFile, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_NE(INVALID_HANDLE_VALUE, hLock);

	std::thread releaser([hLock]() {
		Sleep(150);
		CloseHandle(hLock);
	});

	pAcct->addBalance(500);
	int saveResult = serialize(items, xmlFile);
	releaser.join();

	EXPECT_EQ(ERROR_SUCCESS, saveResult);

	deleteAllAccounts();
	std::vector<AccountBase*> loaded;
	ASSERT_EQ(ERROR_SUCCESS, deserialize(xmlFile, loaded));
	DeleteFileA(xmlFile);

	ASSERT_EQ(1u, loaded.size());
	EXPECT_EQ(1500, loaded[0]->getBalance());

	deleteAllAccounts();
	clearTransactionsAndMappings();
}

TEST(TestString, TestGlobMatchs) {
	EXPECT_TRUE(Utils::isGlobMatch(L"LoWeS.Com", L"lo*"));
	EXPECT_FALSE(Utils::isGlobMatch(L"LoWeS.Com", L"Zo*"));
	EXPECT_FALSE(Utils::isGlobMatch(L"LoWeS.Com", L"li*"));
	EXPECT_TRUE(Utils::isGlobMatch(L"LoWeS.Com", L"lo???????"));
	EXPECT_TRUE(Utils::isGlobMatch(L"LoWeS.Com", L"?owes*"));
}
