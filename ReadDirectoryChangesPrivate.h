//
//	The MIT License
//
//	Copyright (c) 2010 James E Beveridge
//
//	Permission is hereby granted, free of charge, to any person obtaining a copy
//	of this software and associated documentation files (the "Software"), to deal
//	in the Software without restriction, including without limitation the rights
//	to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
//	copies of the Software, and to permit persons to whom the Software is
//	furnished to do so, subject to the following conditions:
//
//	The above copyright notice and this permission notice shall be included in
//	all copies or substantial portions of the Software.
//
//	THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//	IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//	FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//	AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//	LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
//	OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
//	THE SOFTWARE.


//	This sample code is for my blog entry titled, "Understanding ReadDirectoryChangesW"
//	http://qualapps.blogspot.com/2010/05/understanding-readdirectorychangesw.html
//	See README.md for overview information.

#pragma once

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

class CReadDirectoryChanges;

namespace ReadDirectoryChangesPrivate
{

    class CReadChangesServer;

    // Expands an 8.3 short file name in the last component of path to its
    // long form. Returns path unchanged if it doesn't need or can't get that.
    std::wstring ExpandShortFileName(const std::wstring& path);

    ///////////////////////////////////////////////////////////////////////////

    // All functions in CReadChangesRequest run in the context of the worker thread.
    // One instance of this object is created for each call to AddDirectory().
    class CReadChangesRequest
    {
    public:
        CReadChangesRequest(CReadChangesServer* pServer, LPCTSTR sz, bool b, DWORD dw, DWORD size);

        ~CReadChangesRequest();

        bool OpenDirectory();

        // Returns false if the read could not be issued; then no completion
        // will arrive for it.
        bool BeginRead();

        // The dwSize is the actual number of bytes sent to the APC.
        void BackupBuffer(DWORD dwSize)
        {
            // We could just swap back and forth between the two
            // buffers, but this code is easier to understand and debug.
            memcpy(&m_BackupBuffer[0], &m_Buffer[0], dwSize);
        }

        void ProcessNotification();

        void RequestTermination()
        {
            // Already closed if the server's termination ran before a read
            // of this request failed.
            if (!m_hDirectory)
                return;
            ::CancelIo(m_hDirectory);
            ::CloseHandle(m_hDirectory);
            m_hDirectory = nullptr;
        }

        const std::wstring& GetDirectory() const { return m_wstrDirectory; }

        CReadChangesServer* const m_pServer;

    protected:

        static VOID CALLBACK NotificationCompletion(
            DWORD dwErrorCode,							// completion code
            DWORD dwNumberOfBytesTransfered,			// number of bytes transferred
            LPOVERLAPPED lpOverlapped);					// I/O information buffer

        // Parameters from the caller for ReadDirectoryChangesW().
        const DWORD		m_dwFilterFlags;
        const bool		m_bIncludeChildren;

        std::wstring	m_wstrDirectory;

        // Result of calling CreateFile().
        HANDLE		m_hDirectory{};

        // Required parameter for ReadDirectoryChangesW().
        OVERLAPPED	m_Overlapped{};

        // Data buffer for the request.
        // Since the memory comes from std::vector's allocator, it will always
        // be aligned as required by ReadDirectoryChangesW().
        std::vector<BYTE> m_Buffer;

        // Double buffer strategy so that we can issue a new read
        // request before we process the current buffer.
        std::vector<BYTE> m_BackupBuffer;
    };

    // The argument of RemoveWatchedDirectoryProc. The caller's thread allocates it and
    // the worker thread deletes it.
    struct CRemoveWatchedDirectoryRequest
    {
        CReadChangesServer* pServer;
        std::wstring wstrDirectory;
    };

    ///////////////////////////////////////////////////////////////////////////

    // All functions in CReadChangesServer run in the context of the worker thread.
    // One instance of this object is allocated for each instance of CReadDirectoryChanges.
    // This class is responsible for thread startup, orderly thread shutdown, and shimming
    // the various C++ member functions with C-style Win32 functions.
    class CReadChangesServer
    {
    public:
        CReadChangesServer(CReadDirectoryChanges* pParent) : m_pBase(pParent)
        {}

        // Called by QueueUserAPC to start orderly shutdown.
        static void CALLBACK TerminateProc(__in  ULONG_PTR arg)
        {
            CReadChangesServer* pServer = (CReadChangesServer*)arg;
            pServer->RequestTermination();
        }

        // Called by QueueUserAPC to add another directory.
        static void CALLBACK AddDirectoryProc(__in  ULONG_PTR arg)
        {
            CReadChangesRequest* pRequest = (CReadChangesRequest*)arg;
            pRequest->m_pServer->AddDirectory(pRequest);
        }

        // Called by QueueUserAPC to stop watching a directory.
        static void CALLBACK RemoveWatchedDirectoryProc(__in  ULONG_PTR arg)
        {
            const std::unique_ptr<CRemoveWatchedDirectoryRequest> pRequest((CRemoveWatchedDirectoryRequest*)arg);
            pRequest->pServer->RemoveWatchedDirectory(pRequest->wstrDirectory);
        }

        // Prepares for another Run() after Terminate(). Call it before the
        // thread starts: APCs can run during thread startup, before Run(), so
        // resetting inside Run() could discard a TerminateProc that already ran.
        void PrepareToRun()
        {
            m_bTerminate = false;
        }

        void Run()
        {
            while (m_nOutstandingRequests || !m_bTerminate)
            {
                ::SleepEx(INFINITE, true);
            }
        }

        CReadDirectoryChanges* const m_pBase;

        // Only the worker thread touches this, so it needs no atomics.
        DWORD m_nOutstandingRequests{};

        // Called when a request's read could not be issued, or completed with
        // an error. No completion is pending for it, so nothing else will
        // delete it: stop tracking it, close its handle and delete it.
        void RemoveFailedRequest(CReadChangesRequest* pBlock)
        {
            // After RequestTermination(), m_pBlocks no longer holds it.
            const auto it = std::find(m_pBlocks.begin(), m_pBlocks.end(), pBlock);
            if (it != m_pBlocks.end())
                m_pBlocks.erase(it);

            --m_nOutstandingRequests;
            pBlock->RequestTermination();
            delete pBlock;
        }

    protected:

        void AddDirectory(CReadChangesRequest* pBlock)
        {
            if (pBlock->OpenDirectory())
            {
                ++m_nOutstandingRequests;
                m_pBlocks.push_back(pBlock);
                if (!pBlock->BeginRead())
                    RemoveFailedRequest(pBlock);
            }
            else
                delete pBlock;
        }

        // Stops watching every request for the directory. Like
        // RequestTermination(), it only cancels the reads: each request
        // deletes itself when its read completes.
        void RemoveWatchedDirectory(const std::wstring& wstrDirectory)
        {
            const auto matches = [&wstrDirectory](const CReadChangesRequest* pBlock)
            {
                const std::wstring& wstrBlock = pBlock->GetDirectory();
                return ::CompareStringOrdinal(
                    wstrBlock.c_str(), static_cast<int>(wstrBlock.size()),
                    wstrDirectory.c_str(), static_cast<int>(wstrDirectory.size()),
                    TRUE) == CSTR_EQUAL;
            };

            const auto it = std::stable_partition(m_pBlocks.begin(), m_pBlocks.end(),
                [&matches](const CReadChangesRequest* pBlock) { return !matches(pBlock); });
            for (auto i = it; i != m_pBlocks.end(); ++i)
                (*i)->RequestTermination();
            m_pBlocks.erase(it, m_pBlocks.end());
        }

        void RequestTermination()
        {
            m_bTerminate = true;

            for (DWORD i = 0; i < m_pBlocks.size(); ++i)
            {
                // Each Request object will delete itself.
                m_pBlocks[i]->RequestTermination();
            }

            m_pBlocks.clear();
        }

        std::vector<CReadChangesRequest*> m_pBlocks;

        bool m_bTerminate{};
    };

}
