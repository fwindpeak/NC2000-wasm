#!/usr/bin/env bash
set -euo pipefail

UPSTREAM_URL="https://github.com/wangyu-/NC2000.git"
UPSTREAM_REMOTE="upstream"
UPSTREAM_BRANCH="new_main"

NEW_BRANCH=false
RUN_BUILD=false
DO_PUSH=false

usage() {
    cat <<EOF
用法: ./sync-upstream.sh [选项]

将当前分支线性 rebase 到上游仓库 (${UPSTREAM_URL} @ ${UPSTREAM_BRANCH})。

选项:
  --new-branch    基于当前分支新建 sync-upstream-YYYYMMDD 分支后再 rebase
  --build         rebase 完成后自动执行 WASM + 前端全量构建验证
  --push          rebase（及可选构建）成功后自动 git push --force-with-lease
  -h, --help      显示此帮助信息
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --new-branch)
            NEW_BRANCH=true
            shift
            ;;
        --build)
            RUN_BUILD=true
            shift
            ;;
        --push)
            DO_PUSH=true
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "未知选项: $1" >&2
            usage
            exit 1
            ;;
    esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

# 1. 检查工作区是否干净
if ! git diff --quiet || ! git diff --cached --quiet; then
    echo "错误: 工作区或暂存区有未提交的改动，请先 commit 或 stash 后再执行同步。" >&2
    git status -s
    exit 1
fi

CURRENT_BRANCH="$(git rev-parse --abbrev-ref HEAD)"
if [[ "$CURRENT_BRANCH" == "HEAD" ]]; then
    echo "错误: 当前处于 detached HEAD 状态，请先切换到具体分支。" >&2
    exit 1
fi

# 2. 确保 upstream remote 存在
if git remote get-url "$UPSTREAM_REMOTE" >/dev/null 2>&1; then
    git remote set-url "$UPSTREAM_REMOTE" "$UPSTREAM_URL"
else
    echo "添加上游远程: ${UPSTREAM_REMOTE} -> ${UPSTREAM_URL}"
    git remote add "$UPSTREAM_REMOTE" "$UPSTREAM_URL"
fi

# 3. 拉取上游最新分支
echo "正在拉取 ${UPSTREAM_REMOTE}/${UPSTREAM_BRANCH}..."
git fetch "$UPSTREAM_REMOTE" "$UPSTREAM_BRANCH"

BEHIND_COUNT="$(git rev-list --count "HEAD..${UPSTREAM_REMOTE}/${UPSTREAM_BRANCH}")"
if [[ "$BEHIND_COUNT" -eq 0 ]]; then
    echo "当前分支 (${CURRENT_BRANCH}) 已包含上游最新提交，无需同步。"
    exit 0
fi

echo "上游共有 ${BEHIND_COUNT} 个新提交："
git log --oneline "HEAD..${UPSTREAM_REMOTE}/${UPSTREAM_BRANCH}" | head -n 20
if [[ "$BEHIND_COUNT" -gt 20 ]]; then
    echo "...（仅显示前 20 条）"
fi

# 4. 备份当前提交点，避免误操作丢失
BACKUP_BRANCH="backup/${CURRENT_BRANCH}-$(date +%Y%m%d-%H%M%S)"
git branch "$BACKUP_BRANCH" HEAD
echo "已创建安全备份分支: ${BACKUP_BRANCH}"

TARGET_BRANCH="$CURRENT_BRANCH"
if [[ "$NEW_BRANCH" == true ]]; then
    TARGET_BRANCH="sync-upstream-$(date +%Y%m%d)"
    if git show-ref --verify --quiet "refs/heads/${TARGET_BRANCH}"; then
        TARGET_BRANCH="sync-upstream-$(date +%Y%m%d-%H%M%S)"
    fi
    echo "切换到新分支: ${TARGET_BRANCH}"
    git checkout -b "$TARGET_BRANCH"
fi

# 5. 执行 rebase
echo "正在将 ${TARGET_BRANCH} rebase 到 ${UPSTREAM_REMOTE}/${UPSTREAM_BRANCH}..."
if ! git rebase "${UPSTREAM_REMOTE}/${UPSTREAM_BRANCH}"; then
    cat <<EOF

========================================
Rebase 遇到冲突，请手动解决后继续：
  1. 修复冲突文件（通常只涉及 feat(wasm) 提交中的核心适配文件）
  2. git add <已解决的文件>
  3. git rebase --continue
若要放弃本次同步：
  git rebase --abort
备份分支仍保留在: ${BACKUP_BRANCH}
========================================
EOF
    exit 1
fi

echo "Rebase 成功！当前领先上游的提交："
git log --oneline "${UPSTREAM_REMOTE}/${UPSTREAM_BRANCH}..HEAD"

# 6. 可选：验证完整构建
if [[ "$RUN_BUILD" == true ]]; then
    echo "开始执行全量构建验证 (web: bun run build:all)..."
    (cd web && bun run build:all)
    echo "全量构建验证通过！"
fi

# 7. 可选：安全强推到远端
if [[ "$DO_PUSH" == true ]]; then
    echo "正在推送到 origin/${TARGET_BRANCH} (--force-with-lease)..."
    git push origin "$TARGET_BRANCH" --force-with-lease
else
    echo ""
    echo "同步完成！验证无误后可使用以下命令推送到远端："
    echo "  git push origin ${TARGET_BRANCH} --force-with-lease"
    echo "确认不再需要后可删除本地备份分支："
    echo "  git branch -D ${BACKUP_BRANCH}"
fi
