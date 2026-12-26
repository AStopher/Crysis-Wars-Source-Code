/*************************************************************************
Crytek Source File.
Copyright (C), Crytek Studios, 2001-2007.
-------------------------------------------------------------------------
$Id$
$DateTime$
Description:  Base-class functionality for downloading files
-------------------------------------------------------------------------
History:
- 16/02/2007   : Steve Humphreys, Created
*************************************************************************/

#include "StdAfx.h"

#include "DownloadTask.h"
#include "HttpsMap.h"
#include <utility>

#include "INetworkService.h"

#include "Game.h"

namespace
{
	int DownloadResult(cry::downloads::Result result)
	{
		using Result = cry::downloads::Result;
		switch (result)
		{
		case Result::complete: return eDS_Done;
		case Result::cancelled: return eFDE_RequestCancelled;
		case Result::invalidUrl: return eFDE_ParseURLFailed;
		case Result::lookup: return eFDE_HostLookupFailed;
		case Result::connection: return eFDE_ConnectFailed;
		case Result::encryption: return eFDE_EncryptionError;
		case Result::rejected: return eFDE_RequestRejected;
		case Result::unauthorized: return eFDE_Unauthorized;
		case Result::forbidden: return eFDE_Forbidden;
		case Result::missing: return eFDE_FileNotFound;
		case Result::server: return eFDE_ServerError;
		case Result::write: return eFDE_FileWriteFailed;
		case Result::diskFull: return eDS_DiskFull;
		case Result::incomplete: return eFDE_FileIncomplete;
		case Result::tooLarge: return eFDE_FileTooBig;
		case Result::invalidArchive: return eDS_Error_Checksum;
		case Result::memory: return eFDE_OutOfMemory;
		default: return eFDE_BadResponse;
		}
	}
}

static bool s_enableDLLogging = true;

CDownloadTask::CDownloadTask()
{
	m_retiring.reserve(4);
	m_currentDownload.destFilename.clear();
	m_currentDownload.md5 = 0;
	m_currentDownload.sourceFilename.clear();

	m_downloadAttempt = 0;
	m_maxDownloadAttempts = 1;
	m_downloadState = eDS_None;

	m_downloadFolderPath.clear();

	m_pListener = NULL;
}

CDownloadTask::~CDownloadTask()
{
	m_pListener = nullptr;
	StopDownloadTask();
}

bool CDownloadTask::StartMapDownload(SFileDownloadParameters& dl, int attempts, IDownloadTaskListener* pListener/*=NULL*/)
{
	if(IsDownloadTaskInProgress())
		return false;

	const auto scheme = cry::downloads::Protocol(dl.sourceFilename.c_str());
	if (scheme == cry::downloads::Scheme::invalid || !GetUserDataFolder(m_downloadFolderPath))
		return false;

	m_downloadFolderPath += "Levels/";
	if (scheme == cry::downloads::Scheme::https)
	{
		// The lobby downloads one map archive into the user's Levels folder.
		// Never treat a server's URL or Content-Disposition as a local filename.
		const auto* info = g_pGame->GetIGameFramework()->GetStoredServerInfo();
		if (!info || info->levelName.empty() || !dl.destPath.empty() || dl.pStream || dl.md5 ||
		    m_retiring.size() >= 4)
			return false;
		CreateDestinationFolder(m_downloadFolderPath);
		char path[ICryPak::g_nMaxPath];
		const char* folder = gEnv->pCryPak->AdjustFileName(m_downloadFolderPath.c_str(), path,
			ICryPak::FLAGS_FOR_WRITING | ICryPak::FLAGS_NO_MASTER_FOLDER_MAPPING);
		if (!folder || !*folder) return false;

		try
		{
			m_https = std::make_unique<cry::downloads::HttpsMap>(dl.sourceFilename.c_str(), folder,
				info->levelName.c_str(), dl.fileSize, attempts);
		}
		catch (const std::exception&)
		{
			return false;
		}
		m_downloadState = eDS_Downloading;
		m_pListener = pListener;
		return true;
	}

	// Preserve the engine transport for legacy HTTP maps.
	m_downloadFolderPath += dl.destPath;
	CreateDestinationFolder(m_downloadFolderPath);
	m_currentDownload = dl;
	m_downloadList.push_back(dl);
	m_downloadAttempt = 0;
	m_maxDownloadAttempts = (attempts >= 1) ? attempts : 1;

	m_pListener = pListener;

	return true;
}

bool CDownloadTask::StartPatchDownload(SFileDownloadParameters& dl)
{
	if(IsDownloadTaskInProgress())
		return false;

	if(s_enableDLLogging)
		CryLog("Downloading patch");

	if (!GetUserDataFolder(m_downloadFolderPath)) return false;
	CreateDestinationFolder(m_downloadFolderPath);
	dl.destPath = m_downloadFolderPath;
	m_currentDownload = dl;
	m_downloadList.push_back(dl);
	m_downloadAttempt = 0;
	m_maxDownloadAttempts = 3;

	// store the filename in the patch system so it can be run later if required.
	INetworkService* pserv = g_pGame->GetIGameFramework()->GetISystem()->GetINetwork()->GetService("GameSpy");
	if(pserv)
	{
		IPatchCheck* pPC = pserv->GetPatchCheck();
		if(pPC && pPC->IsAvailable())
		{
			string filename;
			filename = m_downloadFolderPath;
			filename += dl.destFilename;
			pPC->SetPatchFileName(filename.c_str());
		}
	}

	return true;
}

void CDownloadTask::Update()
{
	std::erase_if(m_retiring, [](const auto& item)
	{
		return item->Status() != cry::downloads::Result::running;
	});

	if (m_https)
	{
		const auto result = m_https->Status();
		if (result == cry::downloads::Result::running)
		{
			if (m_pListener) m_pListener->OnDownloadProgress(m_https->Progress());
			return;
		}

		// Detach before dispatch so a callback can safely start another request.
		// The local owner keeps the archive alive until CryPak finishes with it.
		auto finished = std::move(m_https);
		auto* listener = std::exchange(m_pListener, nullptr);
		m_downloadState = eDS_None;
		if (listener) listener->OnDownloadFinished(DownloadResult(result), finished->Path());
		return;
	}

	if(m_downloadState == eDS_None && m_downloadList.empty())
		return;

	INetworkService* pserv = g_pGame->GetIGameFramework()->GetISystem()->GetINetwork()->GetService("GameSpy");
	if(pserv)
	{
		IFileDownloader* pfd = pserv->GetFileDownloader();
		if(pfd && pfd->IsAvailable())
		{
			switch(m_downloadState)
			{
				default:
				case eDS_None:
					// no file downloading. Start one now.
					DownloadNextFile();
					break;

				case eDS_Downloading:
					// update listener
					if(m_pListener)
						m_pListener->OnDownloadProgress(pfd->GetDownloadProgress());

					// wait for download to finish
					if(!pfd->IsDownloading())
					{
						m_downloadState = eDS_Done;
					}
					break;

				case eDS_Done:
				{
					// validate will restart the download if it failed, and call the listeners OnDownloadFinished()
					ValidateDownload();
					m_downloadState = eDS_None;
					break;
				}
			}
		}
	}
}

void CDownloadTask::DetachListener(IDownloadTaskListener* listener)
{
	if (listener && listener == m_pListener)
	{
		m_pListener = nullptr;
		StopDownloadTask();
	}
}

void CDownloadTask::StopDownloadTask()
{
	auto* listener = std::exchange(m_pListener, nullptr);
	if (m_https)
	{
		m_https->Cancel();
		// Do not wait for an outstanding socket read in a menu callback.
		m_retiring.push_back(std::move(m_https));
	}
	else if (m_downloadState == eDS_Downloading && g_pGame)
	{
		auto service = g_pGame->GetIGameFramework()->GetISystem()->GetINetwork()->GetService("GameSpy");
		if (auto* downloader = service ? service->GetFileDownloader() : nullptr)
			downloader->Stop();
	}
	m_downloadState = eDS_None;
	m_downloadList.clear();
	m_currentDownload.sourceFilename.clear();
	m_downloadAttempt = 0;
	if (listener) listener->OnDownloadFinished(eFDE_RequestCancelled, nullptr);
}

bool CDownloadTask::IsDownloadTaskInProgress() const
{
	return m_downloadState != eDS_None || !m_downloadList.empty();
}

int CDownloadTask::GetNumberOfFilesRemaining() const
{
	return m_downloadList.size();
}

float CDownloadTask::GetCurrentFileProgress() const
{
	if (m_https) return m_https->Progress();
 	INetworkService* pserv = g_pGame->GetIGameFramework()->GetISystem()->GetINetwork()->GetService("GameSpy");
 	if(pserv)
 	{
 		IFileDownloader* pfd = pserv->GetFileDownloader();
 		if(pfd && pfd->IsAvailable())
 		{
 			return pfd->GetDownloadProgress();
 		}
 	}

	return 0.0f;
}

void CDownloadTask::DownloadNextFile()
{
	INetworkService* pserv = g_pGame->GetIGameFramework()->GetISystem()->GetINetwork()->GetService("GameSpy");
	if(pserv)
	{
		IFileDownloader* pfd = pserv->GetFileDownloader();
		if(pfd && pfd->IsAvailable())
		{
			if(!m_downloadList.empty())
			{
				// first check to see if the file exists already (except the index file - always DL this)
				m_currentDownload = m_downloadList.front();
				m_downloadList.pop_front();
				m_currentDownload.destPath = m_downloadFolderPath;
				if(!FileExists(m_currentDownload.destPath + "/" + m_currentDownload.destFilename, m_currentDownload.fileSize))
				{
					if(s_enableDLLogging)
						CryLog("Downloading file: %s", m_currentDownload.destFilename.c_str());
					m_downloadAttempt = 0;
					pfd->DownloadFile(m_currentDownload);
					m_downloadState = eDS_Downloading;
				}
				else
				{
					if(s_enableDLLogging)
						CryLog("File exists (skipping): %s", m_currentDownload.destFilename.c_str());
					m_downloadState = eDS_Done;	
				}
			}
			else
			{
				// no more files. 
				m_downloadState = eDS_None;
				m_downloadList.clear();
				m_currentDownload.sourceFilename.clear();
				m_downloadAttempt = 0;
			}
		}
	}
}

uint64 CDownloadTask::GetMD5FromString(const unsigned char* md5str)
{
	if(!md5str)
		return 0;

	uint64 md5Out = 0;

	for(int i=0; i<16; ++i)
	{
		char thisbyte[3];
		thisbyte[0] = md5str[2 * i];
		thisbyte[1] = md5str[2 * i + 1];
		thisbyte[2] = 0;

		int result = 0;
		sscanf(thisbyte, "%x", &result);
		md5Out += (uint64(result) << (56 - 8*i));
	}

	return md5Out;
}

int CDownloadTask::ValidateDownload()
{
	int state = eDS_Done;

	INetworkService* pserv = g_pGame->GetIGameFramework()->GetISystem()->GetINetwork()->GetService("GameSpy");
	if(pserv)
	{
		IFileDownloader* pfd = pserv->GetFileDownloader();
		if(pfd && pfd->IsAvailable())
		{
			int error = pfd->GetDownloadError();
			if(error != eFDE_NoError)
			{
				state = error;
			}
		}
	}

	// first check we have a filename to validate...
	if(state == eDS_Done && m_currentDownload.destFilename.empty())
		state = eDS_Error_FileNotFound;
	
	// check the file exists and is of the expected size
	string fileName = m_downloadFolderPath + "/" + m_currentDownload.destFilename;
	int expectedSize = m_currentDownload.fileSize;
	if(expectedSize == 0)
		expectedSize = -1;
	if(state == eDS_Done && !FileExists(fileName, expectedSize))
		state = eDS_Error_FileNotFound;

	// get the checksum from the downloader
	const unsigned char* md5Checksum = NULL;
	if(state == eDS_Done && pserv)
	{
		IFileDownloader* pfd = pserv->GetFileDownloader();
		if(pfd && pfd->IsAvailable())
		{
			md5Checksum = pfd->GetFileMD5();
		}
	}
	// NB if file already existed locally, it wasn't downloaded. Probably need to md5 at load-time.
	if(state == eDS_Done && md5Checksum != 0 && m_currentDownload.md5 != 0)
	{
		if(m_currentDownload.md5 != GetMD5FromString(md5Checksum))
			state = eDS_Error_Checksum;
	}

	if(state != eDS_Done)
	{
		++m_downloadAttempt;
		if(m_downloadAttempt < m_maxDownloadAttempts)
		{
			if(s_enableDLLogging)
				CryLog("Download failed, retrying: %s", m_currentDownload.destFilename.c_str());
			m_downloadList.push_front(m_currentDownload);
			m_downloadState = eDS_Downloading;
		}
		else
		{
			if(s_enableDLLogging)
				CryLog("Download failed, giving up: %s", m_currentDownload.destFilename.c_str());

			// update listener
			if (auto* listener = std::exchange(m_pListener, nullptr))
				listener->OnDownloadFinished(state, nullptr);
		}
	}

	if(state == eDS_Done)
	{
		if(s_enableDLLogging)
			CryLog("File downloaded ok");

		if (auto* listener = std::exchange(m_pListener, nullptr))
			listener->OnDownloadFinished(state, fileName);
	}

	return state;
}

bool CDownloadTask::FileExists(string file, int expectedSize)
{
	// if we don't know how big a file to expect, we should always redownload it.
	if(expectedSize == 0)
		return false;

	bool ok = true;
	ICryPak* pPak = gEnv->pCryPak;
	if(pPak)
	{
		FILE* pFile = pPak->FOpen(file, "r", ICryPak::FLAGS_NO_FULL_PATH);
		if(!pFile)
			ok = false;
		else if(expectedSize != -1)	// -1 means 'don't care'
		{
			if(pPak->FGetSize(pFile) != expectedSize)
				ok = false;
		}
		if (pFile) pPak->FClose(pFile);
	}

	return ok;
}

bool CDownloadTask::GetUserDataFolder(string& path)
{
	// can't save into the game folder, so we must use the My Games folder instead.
	const char* user = gEnv->pCryPak ? gEnv->pCryPak->GetAlias("%USER%", false) : nullptr;
	if (!user || !*user) return false;
	path = user;
	path += "/Downloads/";
	return true;
}

bool CDownloadTask::CreateDestinationFolder(string& folder)
{
	ICryPak* pPak = gEnv->pCryPak;
	if(pPak)
		pPak->MakeDir(folder.c_str());

	return true;
}