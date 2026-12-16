/**
	Copyright (c) 2009 James Wynn (james@jameswynn.com)
	Permission is hereby granted, free of charge, to any person obtaining a copy
	of this software and associated documentation files (the "Software"), to deal
	in the Software without restriction, including without limitation the rights
	to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
	copies of the Software, and to permit persons to whom the Software is
	furnished to do so, subject to the following conditions:
	The above copyright notice and this permission notice shall be included in
	all copies or substantial portions of the Software.
	THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
	IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
	FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
	AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
	LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
	OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
	THE SOFTWARE.
	James Wynn james@jameswynn.com
*/

#include <FileWatcher/FileWatcherOSX.h>

#if FILEWATCHER_PLATFORM == FILEWATCHER_PLATFORM_KQUEUE

#include <sys/event.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <memory>
#include <set>
#include <stack>

namespace FW
{
	// Closing a descriptor also unregisters its vnode from kqueue. Keep a single
	// owner for directories and files, including partially constructed watches.
	struct WatchedPath
	{
		int fd = -1;
		dev_t device = 0;
		ino_t inode = 0;

		WatchedPath(int queue, WatchID id, const String& name)
		{
			fd = open(name.c_str(), O_EVTONLY | O_CLOEXEC);
			if (fd < 0) return;

			struct stat info;
			struct kevent change;
			EV_SET(&change, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
				   NOTE_DELETE | NOTE_EXTEND | NOTE_WRITE | NOTE_ATTRIB | NOTE_RENAME | NOTE_REVOKE,
				   0, reinterpret_cast<void*>(id));
			if (fstat(fd, &info) < 0 || kevent(queue, &change, 1, nullptr, 0, nullptr) < 0)
			{
				close(fd);
				fd = -1;
				return;
			}
			device = info.st_dev;
			inode = info.st_ino;
		}

		WatchedPath(const WatchedPath&) = delete;
		WatchedPath& operator=(const WatchedPath&) = delete;
		~WatchedPath() { if (fd >= 0) close(fd); }
	};

	using Directory = std::unique_ptr<DIR, decltype(&closedir)>;

	struct WatchStruct
	{
		int mQueue;
		WatchID mWatchID;
		WatchID mRootID;
		String mDirName;
		FileWatchListener* mListener;
		WatchedPath mDirectory;
		std::map<String, WatchedPath> mFiles;

		WatchStruct(int queue, WatchID id, WatchID root, const String& name, FileWatchListener* listener)
			: mQueue(queue), mWatchID(id), mRootID(root), mDirName(name), mListener(listener),
			  mDirectory(queue, id, name)
		{
			if (mDirectory.fd < 0) throw FileNotFoundException(name);
			rescan(false);
		}

		void handleAction(const String& filename, Action action)
		{
			mListener->handleFileAction(mWatchID, mDirName, filename, action);
		}

		void rescan(bool notify = true)
		{
			Directory dir(opendir(mDirName.c_str()), closedir);
			if (!dir) return;
			std::set<String> present;
			while (auto* item = readdir(dir.get()))
			{
				const String name = mDirName + "/" + item->d_name;
				struct stat info;
				if (stat(name.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) continue;
				present.insert(name);

				// An atomic save can replace the inode under an unchanged name.
				auto found = mFiles.find(name);
				const bool replaced = found != mFiles.end();
				if (replaced)
				{
					if (found->second.inode == info.st_ino && found->second.device == info.st_dev)
						continue;
					mFiles.erase(found);
				}
				auto entry = mFiles.try_emplace(name, mQueue, mWatchID, name).first;
				if (entry->second.fd < 0)
				{
					mFiles.erase(entry); // Renamed again while we were scanning.
					continue;
				}
				if (notify) handleAction(name, replaced ? Actions::Modified : Actions::Add);
			}

			for (auto it = mFiles.begin(); it != mFiles.end();)
			{
				if (present.count(it->first)) { ++it; continue; }
				if (notify) handleAction(it->first, Actions::Delete);
				it = mFiles.erase(it);
			}
		}

		void changed(const struct kevent& event)
		{
			if (event.ident == static_cast<uintptr_t>(mDirectory.fd)
				|| (event.fflags & (NOTE_DELETE | NOTE_RENAME | NOTE_REVOKE)))
			{
				rescan();
				return;
			}
			for (const auto& file : mFiles)
			{
				if (event.ident == static_cast<uintptr_t>(file.second.fd))
				{
					handleAction(file.first, Actions::Modified);
					return;
				}
			}
		}
	};

	void FileWatcherOSX::update()
	{
		// A single queue serves all watched directories. Dispatch by ID, even
		// for directory events. Bound work per editor update on busy volumes.
		struct kevent event;
		for (int i = 0; i < 256; ++i)
		{
			if (kevent(mDescriptor, nullptr, 0, &event, 1, &mTimeOut) <= 0) break;
			if (event.filter != EVFILT_VNODE || (event.flags & EV_ERROR)) continue;
			auto watch = mWatches.find(reinterpret_cast<WatchID>(event.udata));
			if (watch != mWatches.end()) watch->second->changed(event);
		}
	}

	FileWatcherOSX::FileWatcherOSX()
		: mDescriptor(kqueue()), mTimeOut{}, mLastWatchID(0)
	{
	}

	FileWatcherOSX::~FileWatcherOSX()
	{
		for (auto& watch : mWatches) delete watch.second;
		if (mDescriptor >= 0) close(mDescriptor);
	}

	WatchID FileWatcherOSX::addWatch(const String& startDirectory, FileWatchListener* listener, bool recursive)
	{
		const WatchID root = mLastWatchID + 1;
		std::stack<String> pending;
		pending.push(startDirectory);
		try
		{
			while (!pending.empty())
			{
				const String path = pending.top();
				pending.pop();
				const WatchID id = ++mLastWatchID;
				auto watch = std::make_unique<WatchStruct>(mDescriptor, id, root, path, listener);
				mWatches.emplace(id, watch.get());
				watch.release();
				if (!recursive) continue;

				Directory dir(opendir(path.c_str()), closedir);
				if (!dir) continue;
				while (auto* item = readdir(dir.get()))
				{
					const String name = item->d_name;
					if (name == "." || name == ".." || name == ".svn" || name == ".git") continue;
					const String child = path + "/" + name;
					struct stat info;
					// Do not recurse through symbolic links back into a parent.
					if (lstat(child.c_str(), &info) == 0 && S_ISDIR(info.st_mode)) pending.push(child);
				}
			}
		}
		catch (...)
		{
			removeWatch(root);
			throw;
		}
		return root;
	}

	void FileWatcherOSX::removeWatch(const String& directory)
	{
		for (const auto& item : mWatches)
		{
			if (item.second->mDirName == directory)
			{
				removeWatch(item.first);
				return;
			}
		}
	}

	void FileWatcherOSX::removeWatch(WatchID id)
	{
		for (auto it = mWatches.begin(); it != mWatches.end();)
		{
			if (it->first != id && it->second->mRootID != id) { ++it; continue; }
			delete it->second;
			it = mWatches.erase(it);
		}
	}

	void FileWatcherOSX::handleAction(WatchStruct*, const String&, unsigned long)
	{
	}
}

#endif // FILEWATCHER_PLATFORM_KQUEUE
