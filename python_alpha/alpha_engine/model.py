from __future__ import annotations

import numpy as np

try:
    import torch
    import torch.nn as nn
    HAS_TORCH = True
except ImportError:
    HAS_TORCH = False


class AlphaSignalModel:
    """Short-horizon microstructure alpha model with PyTorch backend and NumPy Ridge fallback."""

    def __init__(self, l2_reg: float = 1e-2, use_torch: bool = True) -> None:
        self.l2_reg = l2_reg
        self.use_torch = use_torch and HAS_TORCH
        self.weights: np.ndarray | None = None
        self.bias: float = 0.0
        self.mean_: np.ndarray | None = None
        self.std_: np.ndarray | None = None
        self._torch_net = None

    def fit(self, X: np.ndarray, y: np.ndarray, epochs: int = 40, lr: float = 1e-2) -> "AlphaSignalModel":
        self.mean_ = X.mean(axis=0)
        self.std_ = np.where(X.std(axis=0) > 1e-9, X.std(axis=0), 1.0)
        Xn = (X - self.mean_) / self.std_

        if self.use_torch:
            net = nn.Sequential(nn.Linear(Xn.shape[1], 16), nn.ReLU(), nn.Linear(16, 1))
            opt = torch.optim.Adam(net.parameters(), lr=lr, weight_decay=self.l2_reg)
            loss_fn = nn.MSELoss()
            xt = torch.tensor(Xn, dtype=torch.float32)
            yt = torch.tensor(y.reshape(-1, 1), dtype=torch.float32)
            for _ in range(epochs):
                opt.zero_grad()
                loss = loss_fn(net(xt), yt)
                loss.backward()
                opt.step()
            self._torch_net = net
        else:
            # Closed-form Ridge regression: (X^T X + lambda I)^-1 X^T y
            Xb = np.hstack([Xn, np.ones((Xn.shape[0], 1))])
            reg = self.l2_reg * np.eye(Xb.shape[1])
            reg[-1, -1] = 0.0
            theta = np.linalg.solve(Xb.T @ Xb + reg, Xb.T @ y)
            self.weights = theta[:-1]
            self.bias = float(theta[-1])
        return self

    def predict(self, X: np.ndarray) -> np.ndarray:
        assert self.mean_ is not None and self.std_ is not None, "Model must be fitted first"
        Xn = (X - self.mean_) / self.std_
        if self.use_torch and self._torch_net is not None:
            with torch.no_grad():
                return self._torch_net(torch.tensor(Xn, dtype=torch.float32)).numpy().reshape(-1)
        assert self.weights is not None
        return Xn @ self.weights + self.bias
