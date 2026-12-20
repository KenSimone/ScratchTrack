#include "AccountInfo.h"
#include "Transaction.h"
#include "Utils.h"
#include "Version.h"
#include "TransactionImporter.h"
#include <limits.h>

std::map<unsigned int, AccountBase*> _idToItem;
extern std::vector<Transaction*> _Transactions;
extern TransactionImporter g_transactionImporter;

using namespace tinyxml2;

AccountBase* AccountItemFromXmlElement(tinyxml2::XMLElement* pAccount);


AccountBase::AccountBase(accountItemType type) : _balance(0), _budgeted(0), _hidden(false), _readOnly(false), _id(ACCOUNT_ID_INVALID)
{
	if (_curId != ACCOUNT_ID_INVALID) {
		_id = _curId;
		_curId++;

		_idToItem[_id] = this;
	}
};

AccountBase::~AccountBase()
{
	auto itr = _idToItem.find(getId());
	if (itr != _idToItem.end()) {
		_idToItem.erase(itr);
	}
}

// Look up the tree item by ID
AccountBase* AccountBase::lookupById(unsigned int id)
{
	auto itr = _idToItem.find(id);
	if (itr != _idToItem.end()) {
		return itr->second;
	}
	return nullptr;
}

void AccountBase::setId(unsigned int id) 
{ 
	_idToItem.erase(_id);
	_id = id;
	_idToItem[_id] = this;
}


// Subclasses should always call base first thing and then add to ppSerializedElement as needed
int AccountBase::serialize(tinyxml2::XMLElement* pParent, tinyxml2::XMLElement** ppSerializedElement)
{
	int ret = ERROR_SUCCESS;

	// Create our element
	tinyxml2::XMLElement* pElement = pParent->GetDocument()->NewElement("accountItem");

	// Serialize our members
	char szBuff[1024] = { 0 };
	WideCharToMultiByte(CP_UTF8, 0, _name.c_str(), -1, szBuff, 1024, nullptr, nullptr);

	pElement->SetAttribute("name", szBuff);
	pElement->SetAttribute("type", getType());
	pElement->SetAttribute("id", _id);
	pElement->SetAttribute("balance", _balance);
	pElement->SetAttribute("budgeted", _budgeted);
	pElement->SetAttribute("hidden", _hidden);
	pElement->SetAttribute("readOnly", _readOnly);

	pParent->InsertEndChild(pElement);

	if (ppSerializedElement) {
		*ppSerializedElement = pElement;
	}

	return ret;
}

static bool isRetryableSaveError(DWORD err)
{
	return err == ERROR_SHARING_VIOLATION ||
		err == ERROR_LOCK_VIOLATION ||
		err == ERROR_ACCESS_DENIED ||
		err == ERROR_USER_MAPPED_FILE;
}

int serialize(std::vector<AccountBase*>& topLevelItems, const char* szFilename)
{
	tinyxml2::XMLDocument doc;
	tinyxml2::XMLElement* pRoot = doc.NewElement("root");
	tinyxml2::XMLElement* pSettings = doc.NewElement("settings");
	tinyxml2::XMLElement* pAccounts = doc.NewElement("accounts");
	tinyxml2::XMLElement* pTransactions = doc.NewElement("transactions");

	doc.InsertFirstChild(pRoot);
	pRoot->InsertFirstChild(pAccounts);
	pRoot->InsertFirstChild(pTransactions);
	pRoot->InsertFirstChild(pSettings);

	pRoot->SetAttribute("version", VER_STRING);

	g_transactionImporter.serialize(pSettings);

	// Serialize accounts
	for (size_t i = 0; i < topLevelItems.size(); i++){
		topLevelItems[i]->serialize(pAccounts, nullptr);
	}

	// Serialize Transactions
	std::vector<Transaction*> Transactions = Transaction::getAllTransactions();
	for (size_t i = 0; i < Transactions.size(); i++) {
		Transactions[i]->serialize(pTransactions);
	}

	std::string tempFilename(szFilename);
	tempFilename += ".tmp";

	// Short exponential backoff (~1.55s total) to ride out transient cloud-drive sync locks
	static const DWORD retryDelaysMs[] = { 50, 100, 200, 400, 800 };
	static const size_t maxRetries = sizeof(retryDelaysMs) / sizeof(retryDelaysMs[0]);

	Utils::doBackups();
	Utils::monitorDataFileForChanges(true);

	int result = ERROR_SUCCESS;

	tinyxml2::XMLError saveErr = tinyxml2::XML_SUCCESS;
	for (size_t attempt = 0; ; attempt++) {
		saveErr = doc.SaveFile(tempFilename.c_str());
		if (saveErr == tinyxml2::XML_SUCCESS) {
			break;
		}
		if (saveErr != tinyxml2::XML_ERROR_FILE_COULD_NOT_BE_OPENED || attempt >= maxRetries) {
			result = (int)saveErr;
			break;
		}
		Sleep(retryDelaysMs[attempt]);
	}

	if (result == ERROR_SUCCESS) {
		for (size_t attempt = 0; ; attempt++) {
			if (MoveFileExA(tempFilename.c_str(), szFilename, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
				break;
			}
			DWORD moveErr = GetLastError();
			if (!isRetryableSaveError(moveErr) || attempt >= maxRetries) {
				result = (int)moveErr;
				break;
			}
			Sleep(retryDelaysMs[attempt]);
		}
	}

	if (result != ERROR_SUCCESS) {
		DeleteFileA(tempFilename.c_str());
	}

	Utils::monitorDataFileForChanges(false);

	return result;
}

int AccountBase::initItemFromXmlElement(tinyxml2::XMLElement* pAccount)
{
	// deserialize
	unsigned int id = 0;
	int balance = 0, budgeted = 0;
	bool hidden = false, readOnly = false;
	pAccount->QueryIntAttribute("budgeted", &budgeted);
	pAccount->QueryIntAttribute("balance", &balance);
	pAccount->QueryUnsignedAttribute("id", &id);
	pAccount->QueryBoolAttribute("hidden", &hidden);
	pAccount->QueryBoolAttribute("readOnly", &readOnly);


	const char* szName = nullptr;
	pAccount->QueryStringAttribute("name", &szName);
	wchar_t szNameW[1024] = { 0 };
	if (szName) {
		MultiByteToWideChar(CP_UTF8, 0, szName, -1, szNameW, 1024);
	}

	setName(szNameW);
	addBalance(balance);
	setBudgeted(budgeted);
	setId(id);
	setHidden(hidden);
	setReadOnly(readOnly);

	return ERROR_SUCCESS;
}

AccountBase* AccountItemFromXmlElement(tinyxml2::XMLElement* pAccount)
{
	AccountBase* pItem = nullptr;

	// deserialize
	unsigned int type = 999;
	pAccount->QueryUnsignedAttribute("type", &type);
	switch (type)
	{
	case AccountBase::ACCOUNT:
		pItem = new Account;
		break;
	case AccountBase::GROUP:
		pItem = new AccountGroup;
		break;
	case AccountBase::ENVELOPE:
		pItem = new AccountEnvelope;
		break;
	}

	pItem->initItemFromXmlElement(pAccount);

	return pItem;

}

int deserialize(const char* szFilename, std::vector<AccountBase*>& topLevelItems)
{
	tinyxml2::XMLDocument doc;
	if (XML_SUCCESS != doc.LoadFile(szFilename)) {
		return -1;
	}

	tinyxml2::XMLElement* pRoot = doc.FirstChildElement();
	if (!pRoot) {
		return -1;
	}

	AccountBase::startDeserialize();

	Transaction::deserialize(pRoot);

	tinyxml2::XMLElement* pSettings = pRoot->FirstChildElement("settings");
	g_transactionImporter.deserialize(pSettings);

	topLevelItems.clear();
	tinyxml2::XMLElement* pAccounts = pRoot->FirstChildElement("accounts");
	if (pAccounts) {
		tinyxml2::XMLElement* pAccount = pAccounts->FirstChildElement("accountItem");
		while (pAccount) {

			auto pItem = AccountItemFromXmlElement(pAccount);

			if (pItem) {
				topLevelItems.push_back(pItem);
			}
			
			// next
			pAccount = pAccount->NextSiblingElement("accountItem");
		}
	}

	AccountBase::stopDeserialize();

	// Second pass so envelopes can resolve default pay-from / pay-to accounts regardless of XML order
	auto envelopes = AccountBase::getAllAccountsOfType(AccountBase::ENVELOPE);
	for (size_t i = 0; i < envelopes.size(); i++) {
		AccountEnvelope* pEnvelope = dynamic_cast<AccountEnvelope*>(envelopes[i]);
		if (pEnvelope) {
			pEnvelope->resolveDefaultAccounts();
		}
	}

	doSerializeFixups();

	return ERROR_SUCCESS;
}

std::vector<AccountBase*> AccountBase::getAllAccountsOfType(accountItemType type)
{
	std::vector<AccountBase*> results;
	for (auto itr = _idToItem.begin(); itr != _idToItem.end(); itr++) {
		if (itr->second->getType() == type) {
			results.push_back(itr->second);
		}
	}

	return results;
}

AccountBase* AccountBase::getParent()
{
	std::vector<AccountBase*> results;
	for (auto itr = _idToItem.begin(); itr != _idToItem.end(); itr++) {
		AccountGroup* pGroup = dynamic_cast<AccountGroup*>(itr->second);
		if (pGroup)
		{
			std::vector<AccountBase*> children = pGroup->getChildren();
			for (auto child = children.begin(); child != children.end(); child++) {
				unsigned int id = (*child)->getId();
				if (id == getId())
				{
					return itr->second;
				}
			}
		}
	}
	return nullptr;
}

// Transaction for self and sub accounts
int AccountBase::getCurrentMonthTransacationTotal()
{
	int ret = 0;

	// Get time as local time
	SYSTEMTIME currentTime = { 0 };
	GetLocalTime(&currentTime);

	// Get all account IDs of interest
	std::set<unsigned int> accountIds;
	getIdsForSelfAndChildren(accountIds);

	// Spin through all transactions
	for (auto itr = _Transactions.begin(); itr != _Transactions.end(); itr++)
	{
		SYSTEMTIME transactionTime = (*itr)->getTimestamp();

		if ((transactionTime.wYear == currentTime.wYear) &&
			(transactionTime.wMonth == currentTime.wMonth))
		{
			if (accountIds.find((*itr)->getEnvelopeId()) != accountIds.end())
			{
				ret += (*itr)->getAmount();
			}
		}
	}

	return ret;
}

int AccountGroup::serialize(tinyxml2::XMLElement* pParent, tinyxml2::XMLElement** ppSerializedElement)
{
	// Serialize base
	tinyxml2::XMLElement* pGroupElement = nullptr;
	AccountBase::serialize(pParent, &pGroupElement);

	// Envelope limit
	pGroupElement->SetAttribute("expenseLimit", getExpenseLimit());

	// Serialize children
	for (size_t i = 0; i < getChildren().size(); i++) {
		getChildren()[i]->serialize(pGroupElement, nullptr);
	}

	if (ppSerializedElement) {
		*ppSerializedElement = pGroupElement;
	}

	return ERROR_SUCCESS;
}

int AccountGroup::initItemFromXmlElement(tinyxml2::XMLElement* pAccount)
{
	AccountBase::initItemFromXmlElement(pAccount);

	int limit = 0;
	pAccount->QueryIntAttribute("expenseLimit", &limit);
	setExpenseLimit(limit);


	tinyxml2::XMLElement* pChild = pAccount->FirstChildElement("accountItem");
	while (pChild)
	{
		AccountBase* pChildItem = AccountItemFromXmlElement(pChild);
		addChild(pChildItem);
		pChild = pChild->NextSiblingElement();
	}
	return ERROR_SUCCESS;
}

int AccountEnvelope::initItemFromXmlElement(tinyxml2::XMLElement* pAccount)
{
	AccountBase::initItemFromXmlElement(pAccount);

	_pendingDefaultPayFromAccountId = ACCOUNT_ID_INVALID;
	_pendingDefaultPayToAccountId = ACCOUNT_ID_INVALID;

	pAccount->QueryUnsignedAttribute("defaultPayFromAccount", &_pendingDefaultPayFromAccountId);
	pAccount->QueryUnsignedAttribute("defaultPayToAccount", &_pendingDefaultPayToAccountId);
	pAccount->QueryIntAttribute("defaultAmount", &_defaultTransactionAmount);
	pAccount->QueryBoolAttribute("isExpense", &_isExpense);
	pAccount->QueryBoolAttribute("virtualAccount", &_isVirtualAccount);
	pAccount->QueryIntAttribute("savingsGoal", &_savingsGoal);

	const char* szCreatedDate = nullptr;
	pAccount->QueryStringAttribute("createdDate", &szCreatedDate);
	if (szCreatedDate) {
		SYSTEMTIME ts = { 0 };
		if (Utils::deserializeTimestamp(szCreatedDate, ts)) {
			_createdDate = ts;
		}
	}

	const char* szName = nullptr;
	pAccount->QueryStringAttribute("defaultPayee", &szName);
	wchar_t szNameW[1024] = { 0 };
	if (szName) {
		MultiByteToWideChar(CP_UTF8, 0, szName, -1, szNameW, 1024);
	}
	
	_defaultTransactionPayee = szNameW;
	return ERROR_SUCCESS;
}

void AccountEnvelope::resolveDefaultAccounts()
{
	if (_pendingDefaultPayFromAccountId != ACCOUNT_ID_INVALID) {
		AccountBase* pDefAcct = AccountBase::lookupById(_pendingDefaultPayFromAccountId);
		if (pDefAcct && pDefAcct->getType() == ACCOUNT) {
			setDefaultTransactionPayFromAccount((Account*)pDefAcct);
		}
		_pendingDefaultPayFromAccountId = ACCOUNT_ID_INVALID;
	}

	if (_pendingDefaultPayToAccountId != ACCOUNT_ID_INVALID) {
		AccountBase* pDefAcctTo = AccountBase::lookupById(_pendingDefaultPayToAccountId);
		if (pDefAcctTo && pDefAcctTo->getType() == ACCOUNT) {
			setDefaultTransactionPayToAccount((Account*)pDefAcctTo);
		}
		_pendingDefaultPayToAccountId = ACCOUNT_ID_INVALID;
	}
}

int AccountEnvelope::serialize(tinyxml2::XMLElement* pParent, tinyxml2::XMLElement** ppSerializedElement)
{
	tinyxml2::XMLElement* pNewElement = nullptr;
	if (!ppSerializedElement) {
		ppSerializedElement = &pNewElement;
	}

	// Add base attributes
	AccountBase::serialize(pParent, ppSerializedElement);

	// Add our own attributes
	char szBuff[1024] = { 0 };
	WideCharToMultiByte(CP_UTF8, 0, _defaultTransactionPayee.c_str(), -1, szBuff, 1024, nullptr, nullptr);

	pNewElement->SetAttribute("defaultPayee", szBuff);
	pNewElement->SetAttribute("defaultAmount", _defaultTransactionAmount);
	pNewElement->SetAttribute("isExpense", _isExpense);
	pNewElement->SetAttribute("virtualAccount", _isVirtualAccount);
	pNewElement->SetAttribute("savingsGoal", _savingsGoal);
	pNewElement->SetAttribute("createdDate", Utils::serializeTimestamp(_createdDate).c_str());
	if (_pDefaultTransactionPayFromAccount) {
		pNewElement->SetAttribute("defaultPayFromAccount", _pDefaultTransactionPayFromAccount->getId());
	}
	if (_pDefaultTransactionPayToAccount) {
		pNewElement->SetAttribute("defaultPayToAccount", _pDefaultTransactionPayToAccount->getId());
	}

	return ERROR_SUCCESS;

}

int Account::initItemFromXmlElement(tinyxml2::XMLElement* pAccount)
{
	AccountBase::initItemFromXmlElement(pAccount);
	pAccount->QueryBoolAttribute("getContributesToBudget", &_isBudgeted);
	pAccount->QueryBoolAttribute("isCCAccount", &_isCCAccount);

	unsigned int temp = ACCOUNT_ID_INVALID;
	pAccount->QueryUnsignedAttribute("paidFromenvelopeId", &temp);
	if (temp != ACCOUNT_ID_INVALID) {
		_isCCAccount = true;
	}

	const char* szLastImportDate = nullptr;
	pAccount->QueryStringAttribute("lastImportDate", &szLastImportDate);
	if (szLastImportDate) {
		SYSTEMTIME ts = { 0 };
		if (Utils::deserializeTimestamp(szLastImportDate, ts)) {
			_lastImportDate = ts;
		}
	}

	return ERROR_SUCCESS;
}

int Account::serialize(tinyxml2::XMLElement* pParent, tinyxml2::XMLElement** ppSerializedElement)
{
	tinyxml2::XMLElement* pNewElement = nullptr;
	if (!ppSerializedElement) {
		ppSerializedElement = &pNewElement;
	}

	// Add base attributes
	AccountBase::serialize(pParent, ppSerializedElement);

	// Add our own attributes
	pNewElement->SetAttribute("getContributesToBudget", _isBudgeted);
	pNewElement->SetAttribute("isCCAccount", _isCCAccount);
	pNewElement->SetAttribute("lastImportDate", Utils::serializeTimestamp(_lastImportDate).c_str());
	return ERROR_SUCCESS;
}

int AccountEnvelope::getAverageDailySpend(int& totalDaysRecorded, int& averageMonthly, bool skipCurrentMonth /*= true*/, int monthFilter /*= -1*/, int yearFilter /*= -1*/)
{
	auto transactions = Transaction::getAllTransactions();

	SYSTEMTIME oldest = { 0 }, newest = { 0 };
	totalDaysRecorded = averageMonthly = 0;

	// If not filtering, use the envelop "born on" date
	if (monthFilter < 0 && yearFilter < 0) {
		GetLocalTime(&newest);
		oldest = getCreatedDate();
	}

	// This is debatable, but newest is the last day of last month, which is bit of a hassle to get
	if (skipCurrentMonth) {
		// Clear all but year and month and set day to one
		WORD year = newest.wYear; WORD month = newest.wMonth;
		memset(&newest, 0, sizeof(newest));
		newest.wMonth = month; newest.wYear = year; newest.wDay = 1;

		// And subtract one day from that
		Utils::subtractDays(newest, 1);
		newest.wHour = 23;
		newest.wMinute = 59;
		newest.wSecond = 59;
	}

	// In the "slide back a month" case it's possible for oldest to end up newer than newest
	// Fix that here.
	if (Utils::compareDates(oldest, newest) > 0) {
		oldest = newest;
	}

	// Now spin through each tranbsaction and accumulate the amount
	int total = 0;
	for (auto itr = transactions.begin(); itr != transactions.end(); itr++) {
		Transaction* pTrans = *itr;

		if (pTrans->getEnvelopeId() == getId() && 
			pTrans->getType() == Transaction::EXPENSE ) 
		{
			SYSTEMTIME ts = pTrans->getTimestamp();

			// Skip things newer than newest (matters if we moved newest back a month)
			if (skipCurrentMonth && Utils::compareDates(ts, newest) > 0) {
				continue; 
			}

			if (yearFilter > 0 && yearFilter != ts.wYear) {
				continue;
			}

			if (monthFilter > 0 && monthFilter != ts.wMonth) {
				continue;
			}

			if (oldest.wYear == 0) {
				oldest = ts;
			}

			if (newest.wYear == 0) {
				newest = ts;
			}

			if (Utils::compareDates(oldest, ts) > 0) {
				oldest = ts;
			}

			if (Utils::compareDates(newest, ts) < 0) {
				newest = ts;
			}

			total += pTrans->getAmount();
		}
	} // for each transaction

	// Figure out how many months we saw
	int monthsSeen = 0;
	for (int y = oldest.wYear; y < newest.wYear; y++) {
		for (int m = oldest.wMonth; m <= 12; m++) {
			monthsSeen++;
		}
	}

	if (oldest.wYear == newest.wYear) {
		monthsSeen += newest.wMonth - oldest.wMonth + 1;
	}
	else {
		monthsSeen += newest.wMonth;
	}

	averageMonthly = (int)(total / (double)monthsSeen);
	if (oldest.wYear && newest.wYear) {
		totalDaysRecorded = Utils::daysDiff(oldest, newest) + 1;
	}

	if (totalDaysRecorded) {
		total /= totalDaysRecorded;
	}

	return total;
}

AccountEnvelope* AccountEnvelope::getOrCreateCCEnvelope()
{
	AccountEnvelope* pEnvelope = dynamic_cast<AccountEnvelope*>(lookupById(ACCOUNT_ID_PAY_CC));
	if (!pEnvelope) {
		pEnvelope = new AccountEnvelope;
		pEnvelope->setId(ACCOUNT_ID_PAY_CC);
	}
	return pEnvelope;
}

unsigned int AccountBase::_curId = 0;


void AccountBase::calcNextAccountId()
{
	// Find our biggest ID and set the seed to that +1
	unsigned int biggestId = 0;
	for (auto itr = _idToItem.begin(); itr != _idToItem.end(); itr++) {
		int itemId = itr->second->getId();
		if (itemId != ACCOUNT_ID_PAY_CC && itemId != ACCOUNT_ID_INVALID) {
			biggestId = itemId;
		}
	}

	_curId = biggestId + 1;
}

void AccountBase::stopDeserialize()
{
	if (_curId != ACCOUNT_ID_INVALID){
		return;
	}

	calcNextAccountId();
}

void doSerializeFixups()
{
	auto envelopes = AccountBase::getAllAccountsOfType(AccountBase::ENVELOPE);
	auto transactions = Transaction::getAllTransactions();
	for (size_t i = 0; i < envelopes.size(); i++) {
		AccountEnvelope* pEnvelope = (AccountEnvelope*)envelopes[i];
		SYSTEMTIME createdDate = pEnvelope->getCreatedDate();

		for (size_t j = 0; j < transactions.size(); j++) {
			if (transactions[j]->getEnvelopeId() == pEnvelope->getId()) {
				if (Utils::compareDates(createdDate, transactions[j]->getTimestamp()) > 0) {
					pEnvelope->setCreatedDate(transactions[j]->getTimestamp());
					createdDate = pEnvelope->getCreatedDate();
				}
			}
		}
	}
}
